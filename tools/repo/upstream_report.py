#!/usr/bin/env python3
"""What this fork changes in upstream reG2, and how to carry the changes across an upstream update.

The base of reG2-3D is the commit of `upstream/main` the branch last forked from or merged with (the git merge
base). Everything the 3D layer adds is meant to be a *new* file; the few upstream files that had to be edited carry
a `reG2-3D` marker on every hunk. This script is the ledger of that, read straight from git:

    python3 tools/repo/upstream_report.py                  # the table: modified / added / removed files
    python3 tools/repo/upstream_report.py --patches DIR    # write one .diff per touched upstream file (for a re-apply)
    python3 tools/repo/upstream_report.py --check          # non-zero exit when a touched file has an unmarked hunk

`--patches` output is what an upstream update is applied from when the merge cannot be done by git itself.

What is *not* ours and stays as upstream has it: nothing in Source/ or port/ except the marked hunks listed here.
"""
import argparse
import difflib
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FORK = os.path.dirname(os.path.dirname(HERE))  # reG2-3D

# Folders that are ours entirely (new code, generated assets, scripts) or that upstream has no copy of: they are
# listed as "added", never as modified.
OURS = ("assets/", "tools/", "docs-3d/")
# Generated tables with no comment syntax of their own: the port's _ui.txt translations (built by
# port/tools/ui_translations.py, checked by its `check`). A line before the first [key] is dropped and one inside an
# entry joins the text, so these files cannot carry the reG2-3D marker; their lines are still counted.
NO_MARKER = ("port/resources/translations/",)
TEXT_EXT = (".c", ".cpp", ".h", ".hpp", ".txt", ".cmake", ".md", ".py", ".sh", ".json", ".yml", ".rc", ".ini")


def git(*args, cwd=FORK):
    r = subprocess.run(["git", "-C", cwd] + list(args), capture_output=True)
    if r.returncode != 0:
        raise SystemExit("git %s failed: %s" % (" ".join(args), r.stderr.decode("utf-8", "replace").strip()))
    return r.stdout


def merged_pr_heads():
    """The upstream PR heads merged into HEAD (refs/remotes/upstream/pr/<N>), oldest merge first.

    A pull request branch merged into our main before upstream merged it is upstream's code, not ours: the ledger
    folds those refs into the base so their hunks are not reported as unmarked reG2-3D edits. Once upstream/main
    carries the same commits the fold is empty (the merge base moves past them)."""
    refs = git("for-each-ref", "--format=%(refname)", "refs/remotes/upstream/pr").decode().split()
    merged = set()
    for ref in refs:
        r = subprocess.run(["git", "-C", FORK, "merge-base", "--is-ancestor", ref, "HEAD"], capture_output=True)
        if r.returncode == 0:
            merged.add(git("rev-parse", ref).decode().strip())
    if not merged:
        return []
    order = []
    merges = git("rev-list", "--first-parent", "--merges", "HEAD").decode().split()
    for m in reversed(merges):
        parents = git("rev-list", "--parents", "-n", "1", m).decode().split()[1:]
        for p in parents[1:]:
            if p in merged and p not in order:
                order.append(p)
    # heads whose merges are not on the first-parent line (octopus / squash-free) follow, by commit date
    rest = sorted(merged - set(order), key=lambda c: git("show", "-s", "--format=%ct", c).decode().strip())
    return order + rest


def base_commit(against="upstream/main"):
    """The upstream commit our branch is measured against: the merge base with upstream, with any upstream PR head
    merged into our branch folded in as a synthetic upstream commit (see merged_pr_heads)."""
    out = git("merge-base", "HEAD", against).decode().strip()
    if not out:
        raise SystemExit("no merge base with %s (is the remote fetched?)" % against)
    cur = out
    for pr in merged_pr_heads():
        r = subprocess.run(["git", "-C", FORK, "merge-tree", "--write-tree", cur, pr], capture_output=True)
        tree = r.stdout.decode().split("\n")[0].strip()
        if r.returncode != 0 or not tree or tree == cur:
            # two PR heads conflict with each other: leave this one out, so its hunks stay reported as unmarked
            continue
        # two parents: the PR head stays an ancestor, so a later PR stacked on it merges from its own base
        cur = git("commit-tree", tree, "-p", cur, "-p", pr, "-m", "upstream pr %s" % pr[:10]).decode().strip()
    return cur


def lines_of(rev, path):
    try:
        blob = git("show", "%s:%s" % (rev, path))
    except SystemExit:
        return None
    return blob.decode("utf-8", "replace").splitlines(True)


def hunk_marked(lines, start, end):
    """A changed hunk carries the reG2-3D marker within two lines of its start (a comment right above the change)."""
    lo = max(0, start - 3)
    return any("reG2-3D" in lines[i] for i in range(lo, min(len(lines), end + 1)))


def compare(base):
    """[(rel, status, changed_lines, unmarked_hunks)], where status is 'modified', 'added', 'removed'."""
    status = {}
    for line in git("diff", "--name-status", base, "HEAD").decode("utf-8", "replace").splitlines():
        parts = line.split("\t")
        if len(parts) < 2:
            continue
        code, rel = parts[0], parts[-1]
        if rel.startswith(OURS) or "3rdParty/" in rel or rel.startswith("docs/"):
            continue
        status[rel] = {"M": "modified", "A": "added", "D": "removed"}.get(code[0], "modified")
    rows = []
    for rel in sorted(status):
        st = status[rel]
        if st != "modified" or not rel.endswith(TEXT_EXT):
            rows.append((rel, st, 0, 0))
            continue
        marker_free = rel.startswith(NO_MARKER)
        old, new = lines_of(base, rel), lines_of("HEAD", rel)
        if old is None or new is None or old == new:
            continue
        changed = 0
        unmarked = 0
        matcher = difflib.SequenceMatcher(None, old, new, autojunk=False)
        for tag, i1, i2, j1, j2 in matcher.get_opcodes():
            if tag == "equal":
                continue
            changed += max(i2 - i1, j2 - j1)
            if marker_free:
                continue
            if tag in ("insert", "replace"):
                if not hunk_marked(new, j1, j2):
                    unmarked += 1
            else:  # a pure deletion has no new lines to carry a marker
                if not hunk_marked(new, max(0, j1 - 1), j1):
                    unmarked += 1
        rows.append((rel, "modified", changed, unmarked))
    return rows


def write_patches(rows, out_dir, base):
    os.makedirs(out_dir, exist_ok=True)
    for old in os.listdir(out_dir):
        if old.endswith(".diff"):
            os.remove(os.path.join(out_dir, old))
    written = 0
    for rel, status, _changed, _unmarked in rows:
        if status != "modified":
            continue
        diff = git("diff", "--no-color", base, "HEAD", "--", rel).decode("utf-8", "replace").splitlines(True)
        if not diff:
            continue
        target = os.path.join(out_dir, rel.replace("/", "__") + ".diff")
        with open(target, "w", encoding="utf-8", newline="\n") as handle:
            handle.writelines(diff)
        written += 1
    return written


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--against", default="upstream/main", help="the upstream ref to compare against (default: upstream/main)")
    parser.add_argument("--patches", default="", help="write one unified diff per modified upstream file here")
    parser.add_argument("--check", action="store_true", help="exit 1 if a modified upstream file has an unmarked hunk")
    args = parser.parse_args()
    base = base_commit(args.against)
    rows = compare(base)
    modified = [r for r in rows if r[1] == "modified"]
    added = [r for r in rows if r[1] == "added"]
    removed = [r for r in rows if r[1] == "removed"]
    print("base %s (%s)" % (base[:10], args.against))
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
        print("%d patches -> %s" % (write_patches(rows, args.patches, base), args.patches))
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
