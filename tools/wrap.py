"""wrap.py <gen folder>: functions of the game that our runtime wraps: sub_X is ours (rt/fable.cpp), game_X the converted one. Can be run again."""
import glob,sys
W=['014F1CBE','009D8650','009D88D0','009D8710','00B46C80','00B23EA0','00B484B0','00408820','00411B90','00410820','00446720','009E42E0','00445BD0','00687CF0','0053D720']
G=sys.argv[1]
for f in glob.glob(G+'/recomp_0*.c'):
    t=o=open(f,encoding='utf-8',errors='surrogateescape').read()
    for w in W: t=t.replace(f'\nvoid sub_{w}(void)\n{{',f'\nvoid game_{w}(void)\n{{')
    if t!=o: open(f,'w',encoding='utf-8',errors='surrogateescape',newline='\n').write(t); print('wrapped in',f)
