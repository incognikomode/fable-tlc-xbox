#!/bin/bash
# build.sh [version]: your own game's programs -> C -> Windows test program -> Xbox app (xbox/out/fable.msix) and the data files for the USB drive
set -e; cd "$(dirname "$0")"; source tools/env.sh; [ -f game.txt ] || { echo "run setup.sh first"; exit 1; }
[ -f genf/.done ] || bash tools/convert.sh
bash tools/cc.sh genf objf /O2; OBJ=objf bash tools/rt.sh; [ -f fable_pc.exe ]
mkdir -p usb/Fable; [ -f img/packs.txt ] || G="$(cat game.txt)" $PY xbox/mkpack.py usb/Fable
OBJ=objf bash xbox/link.sh; [ -f xbox/pkg/App.exe ]; bash xbox/pack.sh ${1:-1.0.0.0}
echo "done: copy usb/Fable to the USB drive, install xbox/out/fable.msix through the Xbox Device Portal"
