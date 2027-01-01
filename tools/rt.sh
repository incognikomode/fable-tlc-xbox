#!/bin/bash
# rt.sh: compiles the hand-written runtime (changed files) and links fable_pc.exe
source "$(dirname "$0")/env.sh"; cd "$ROOT"; export MSYS2_ARG_CONV_EXCL='*'; OBJ=${OBJ:-obj}; export GL R=${R:-rto}; [ -n "$GL" ] && R=rtg; mkdir -p $R; n=()
for i in sh9.inc:d3d9.cpp layout9.inc:d3d9.cpp dev9.inc:d3d9.cpp d3dx9.inc:d3d9.cpp mss.inc:snd.cpp post.inc:fable.cpp snap.inc:core.cpp vfs.h:win.cpp ini.inc:fable.cpp xscheme.inc:fable.cpp; do [ rt/${i%:*} -nt rt/${i#*:} ] && touch rt/${i#*:}; done
[ "$ROOT/rt/music.inc" -nt "$ROOT/rt/snd.cpp" ] && touch "$ROOT/rt/snd.cpp"
for f in core win more msg gdi snd d3d9 pad check fable film net hooks pc; do [ $R/$f.obj -nt rt/$f.cpp ] && [ $R/$f.obj -nt rt/rt.h ] || n+=($f); done
[ ${#n[@]} -gt 0 ] && printf '%s\n' "${n[@]}" | xargs -P 4 -I{} sh -c 'cl /nologo /c /std:c++20 $GL "/DRECOMP_TLS=$TLS" /O2 /EHsc /MD /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /Igen /FI array /FI algorithm rt/{}.cpp /Fo$R/{}.obj 2>&1 | grep -E "error|fatal" | head -15'
for f in "${n[@]}"; do [ $R/$f.obj -nt rt/$f.cpp ] || { echo "$f did not compile"; exit 1; }; done
cl /nologo /c $GL "/DRECOMP_TLS=$TLS" /O2 /MD /w /D_CRT_SECURE_NO_WARNINGS /Igen /Ixboxrecomp/src/kernel /Ixboxrecomp/include /Ixboxrecomp/src rt/jmp.c $(ls gen/fixes.c 2>/dev/null) xboxrecomp/src/kernel/recomp_cxx.c /Fo$R/ 2>&1 | grep -E "error"
[ -n "$NOLINK" ] || link /nologo $LX /OUT:${EXE:-fable_pc}.exe /DEBUG:NONE /MAP:${EXE:-fable_pc}.map /STACK:0x1000000 $(ls $R/*.obj) $(ls $OBJ/recomp_*.obj | grep -v stubs_unresolved) 2>&1 | grep -v "^ " | head -20
