#!/bin/bash
# convert.sh: your own game's programs -> C (gen/, and the quicker genf/); the result is game code, never share it
set -e -o pipefail; source "$(dirname "$0")/env.sh"; cd "$ROOT"; rm -rf gen genf work; mkdir -p gen genf work
$PY tools/merge.py; $PY tools/seedfix.py
( cd xboxrecomp; D=$W/work; $PY -m tools.disasm $W/img/fable.xbe -o $D/disasm --seed-functions $W/img/seeds.json; $PY -m tools.func_id $W/img/fable.xbe --functions $D/disasm/functions.json --strings $D/disasm/strings.json --xrefs $D/disasm/xrefs.json -o $D/func_id; $PY -m tools.recomp $W/img/fable.xbe --all --split-lines 30000 --disasm-dir $D/disasm --func-id-dir $D/func_id -o $D/recomp --icall-sites $D/recomp/icall_sites.json --gen-dir $W/gen --game-name Fable ) > lift.log 2>&1 || { echo "the conversion failed"; tail -5 lift.log; exit 1; }
$PY tools/stubs.py; $PY tools/chunks.py 462 msvcr71.dll msvcp71.dll | tail -2; $PY tools/flags.py; $PY tools/hooks.py; $PY tools/fastgen.py gen genf; $PY tools/wrap.py genf; cp gen/recomp_{dispatch,hle,stubs_unresolved}.c genf/; $PY tools/stubs.py
# repairs: functions that were cut off too early, and functions the converter did not find
REDO=1 $PY tools/piece.py 0479 B20070:111 DDF090:11F7 121F86F:1FCE 4B00C0:9A | tail -1
$PY tools/more.py 0480 454A4E 456037 462433 4A1C86 4E213B 4E2333 4E4477 4E6232 8F92FD 9F5DEF A446FA | tail -1
$PY tools/hud.py genf; $PY tools/hold.py genf; $PY tools/wrap.py genf
touch genf/.done
