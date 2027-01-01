#!/bin/bash
# setup.sh "<your Fable The Lost Chapters folder>": fetches the open toolkit, adds our changes, takes the programs out of your own game folder
set -e; source "$(dirname "$0")/tools/env.sh"; cd "$ROOT"; G="$1"; [ -f "$G/Fable.exe" ] || { echo 'usage: bash setup.sh "<folder with Fable.exe>"'; exit 1; }; G="$(cygpath -m "$(realpath "$G")")"
BASE=https://github.com/danfreitas97/turok-evolution-recomp; REV=3e5425b5f3b53b181d990db5a7b2309e28ec339d   # carries the xboxrecomp toolkit this port was made with
if [ ! -f xboxrecomp/.patched ]; then
	mkdir -p base; git -C base init -q
	git -C base config core.autocrlf false; git -C base fetch -q --depth 1 $BASE $REV; git -C base checkout -q -f FETCH_HEAD
	rm -rf "$ROOT/xboxrecomp"; cp -r base/xboxrecomp xboxrecomp; patch -d xboxrecomp -p1 --no-backup-if-mismatch -s < port/xboxrecomp.patch; touch xboxrecomp/.patched
fi
$PY -m pip install -q -r tools/requirements.txt
mkdir -p mods img; for f in Fable.exe msvcp71.dll msvcr71.dll; do cp "$G/$f" mods/${f,,}; done
( cd mods; sha256sum -c --quiet ../port/files.sha256 ) || { echo "these are not the files of the Steam version this port was made with: only that one works"; exit 1; }
echo "$G" > game.txt; echo "ready: now run  bash build.sh"
