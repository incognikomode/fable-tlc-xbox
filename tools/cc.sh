#!/bin/bash
# cc.sh <source folder> <object folder> [flags]: compiles the converted code, only what changed
source "$(dirname "$0")/env.sh"; cd "$ROOT"; export MSYS2_ARG_CONV_EXCL='*'; S=$1; O=$2; shift 2; mkdir -p $O; export FL="$*" O
mkdir -p work/oldpieces; for o in $O/recomp_*.obj; do [ -e $o ] || continue; x=${o##*/}; [ -f $S/${x%.obj}.c ] || mv -f $o work/oldpieces/; done   # objects whose source is gone
new=(); for f in $S/recomp_*.c; do x=${f##*/}; o=$O/${x%.c}.obj; [ $o -nt $f ] && [ $o -nt gen/recomp_types.h ] || new+=($f); done; echo "${#new[@]} files"
[ ${#new[@]} -gt 0 ] && printf '%s\n' "${new[@]}" | xargs -P ${JOBS2:-10} -I{} sh -c 'cl /nologo /c /DRECOMP_TLS= /DNDEBUG /Igen /Ixboxrecomp/include /Ixboxrecomp/src/kernel /Ixboxrecomp/src /Ixboxrecomp/src/config /MD /bigobj /w /we4013 $(case {} in none) echo;; *) echo $FL;; esac) {} "/Fo$O/$(basename {} .c).obj"' > $O/cl.log 2>&1
grep -E "error" $O/cl.log | cut -c1-200 | sort | uniq -c | sort -rn | head -12; ls $O/*.obj | wc -l
