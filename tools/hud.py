"""hud.py <gen folder>: the name of the HUD layout (PLAYER_GUI_PC in the program) becomes the variable g_guiName of rt/fable.cpp. Can be run again."""
import sys,glob
for f in glob.glob(sys.argv[1]+'/recomp_0*.c'):
    t=open(f,encoding='utf-8',errors='surrogateescape').read()
    if '0x123173C' in t:
        i=t.index('\n',t.rindex('#include',0,3000))+1; t=t[:i]+'extern unsigned int g_guiName; // tools/hud.py\n'+t[i:].replace('0x123173C','g_guiName'); open(f,'w',encoding='utf-8',errors='surrogateescape',newline='\n').write(t); print('changed',f)
