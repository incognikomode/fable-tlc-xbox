#!/bin/bash
# link.sh: links the PC build's own object files once more as an Xbox app
source "$(dirname "$0")/../tools/env.sh"; cd "$ROOT/xbox"; export MSYS2_ARG_CONV_EXCL='*'; mkdir -p out pkg
cl /nologo /c /std:c++20 /O2 /EHsc /MD /utf-8 /bigobj /D_WIN32_WINNT=0x0A00 /DUNICODE /D_UNICODE /I../gen /FI array /FI algorithm app.cpp /Foout/app.obj > out/cl.log 2>&1 || { grep error out/cl.log | cut -c1-250 | head -20; exit 1; }
cl /nologo /c /O2 /MD entry_app.c /Foout/entry_app.obj > /dev/null
N=; for l in kernel32 user32 gdi32 advapi32 shell32 ole32 oleaut32 winmm version libcmt dbghelp xinput dinput8 dxgi; do N="$N /nodefaultlib:$l.lib"; done
link /nologo /out:pkg/App.exe /map:out/App.map /debug:none $LX /opt:ref /subsystem:windows /entry:flEntry /appcontainer $N out/app.obj out/entry_app.obj $(ls ../${R:-rto}/*.obj | grep -v /pc.obj) $(ls ../${OBJ:-objf}/recomp_*.obj | grep -v stubs_unresolved) WindowsApp.lib d3d11.lib d3dcompiler.lib xaudio2.lib mfplat.lib mfreadwrite.lib mfuuid.lib dxguid.lib uuid.lib oldnames.lib /ignore:4217,4286,4049 > out/link.log 2>&1; r=$?
grep unresolved out/link.log | sed -E 's/.*external symbol ("[^"]*" )?\(?([^ )]+).*/\2/' | sort -u | tr '\n' ' '; grep error out/link.log | grep -v unresolved | cut -c1-220 | head; ls -la pkg/App.exe; exit $r
