#!/bin/sh
# reG2-3D: sets the local git configuration a fresh clone does not carry (remotes, auto-push hook).
# The project/VS Code/CI files are tracked; this script only fills the per-clone settings.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
FORK=$(dirname "$(dirname "$HERE")")
cd "$FORK"
git config core.hooksPath tools/repo/git-hooks
git remote get-url origin >/dev/null 2>&1 || git remote add origin https://github.com/Kaczi249/reG2-3D.git
git remote get-url upstream >/dev/null 2>&1 || git remote add upstream https://github.com/reG2-project/reG2.git
git remote get-url gta2re >/dev/null 2>&1 || git remote add gta2re https://github.com/CriminalRETeam/gta2_re.git
git fetch --quiet origin main 2>/dev/null || true
git fetch --quiet upstream main 2>/dev/null || true
git fetch --quiet gta2re master 2>/dev/null || true
echo "reG2-3D: core.hooksPath=$(git config --get core.hooksPath)"
echo "reG2-3D: remotes: $(git remote | tr '\n' ' ')"
if [ -z "$(git config --get user.name || true)" ] || [ -z "$(git config --get user.email || true)" ]; then
    echo "reG2-3D: set git user.name and user.email before committing: git config user.name ...; git config user.email ..." >&2
fi
