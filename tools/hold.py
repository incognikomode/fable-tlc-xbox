"""hold.py <gen folder>: with a controller, the lock-on trigger works while it is held (like on the original Xbox), whatever the PC game's setting says. Can be run again."""
import sys,glob
for f in glob.glob(sys.argv[1]+'/recomp_0*.c'):
    t=open(f,encoding='utf-8',errors='surrogateescape').read(); i=t.find('\nvoid sub_00445B80(void)\n{')
    if i<0 or 'padHold' in t: continue
    a='SET_LO8(eax, '; k=t.index('0x48)',i); j=t.rindex('\n',0,k)+1; e=t.index('\n',k); t=t[:i]+'\nint padHold(void);'+t[i:e]+' if (padHold()) SET_LO8(eax, 0);'+t[e:]
    open(f,'w',encoding='utf-8',errors='surrogateescape',newline='\n').write(t); print('changed',f)
