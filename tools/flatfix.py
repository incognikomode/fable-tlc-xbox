"""flatfix.py: number of entries in the quick part of the function table, after pieces were added"""
import re
d=open('gen/recomp_dispatch.c').read(); b=int(re.search(r'g_flat_base = 0x([0-9A-F]+)',d)[1],16); s=int(re.search(r'g_flat_span = 0x([0-9A-F]+)',d)[1],16)
E=[int(x,16) for x in re.findall(r'^    \{ 0x([0-9A-F]{8})u,',d,re.M)]; f=sum(e<b for e in E); n=sum(b<=e<b+s for e in E)
d=re.sub(r'(g_flat_first = )\d+',lambda m:m[1]+str(f),d); d=re.sub(r'(g_flat_count = )\d+',lambda m:m[1]+str(n),d); open('gen/recomp_dispatch.c','w',newline='\n').write(d); open('genf/recomp_dispatch.c','w',newline='\n').write(d); print('quick table',f,n)
