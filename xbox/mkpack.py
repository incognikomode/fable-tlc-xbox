"""mkpack.py <out folder>: the user's own game files in several packs of about 900 MB (own console only)"""
import os,struct,sys
R=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); ONLY=sys.argv[2:] ; G=os.environ['G']; out=sys.argv[1]; L=[]
SKIP=('support/','redist/','directx/')   # the user's own things stay where they are
for r,_,fs in os.walk(G):
    for f in fs:
        p=os.path.join(r,f); n=os.path.relpath(p,G).replace('\\','/')
        if n.lower().startswith(SKIP) or f.lower().endswith(('.exe','.dll','.pyd','.ico','.log','.lnk','.zip','.bmp','.vdf','.pdf','.rtf','.html','.cat','.idx')): continue
        L.append((n,p,os.path.getsize(p)))
if ONLY: L=[(os.path.relpath(os.path.join(r,f),G).replace('\\','/'),os.path.join(r,f),os.path.getsize(os.path.join(r,f))) for r,_,fs in os.walk(G+'/'+ONLY[1]) for f in fs]   # mkpack.py <out> <number> <folder>: one extra pack
L.sort(key=lambda x:x[0].lower()); parts=[[]]; s=0
for x in L:
    if s+x[2]>520e6: parts.append([]); s=0
    parts[-1].append(x); s+=x[2]+4096
if not ONLY: parts[-1]+=[(n,G+'/'+n,os.path.getsize(G+'/'+n)) for n in ['Eula.dll','strings.dll','ConfigDetect.dll']+['data/Tattoos/'+f for f in sorted(os.listdir(G+'/data/Tattoos')) if f.lower().endswith('.bmp')]]   # texts the game reads out of these libraries, and pictures the rule above leaves out
KEEP=os.environ.get('LAST')   # LAST=1: write only the last pack again
for k,A in enumerate(parts,int(ONLY[0]) if ONLY else 1):
    idx=sum(20+len(n.encode()) for n,_,_ in A); at=(16+idx+65535)//65536*65536
    if KEEP and k<len(parts): continue
    t=b''; o=open(f'{out}/fb{k}.pak','wb')
    for n,p,z in A: e=n.encode(); t+=struct.pack('<QQI',z,at,len(e))+e; at=(at+z+4095)//4096*4096
    o.write(b'BFPK1\0\0\0'+struct.pack('<II',len(A),len(t))+t); q=0
    for n,p,z in A:
        a,=struct.unpack_from('<Q',t,q+8); q+=20+len(n.encode()); o.seek(a)
        with open(p,'rb') as f:
            while d:=f.read(1<<22): o.write(d)
    o.close(); print(f'fb{k}.pak',len(A),'files',os.path.getsize(f'{out}/fb{k}.pak')>>20,'MB')
open(R+'/img/packs.txt','w').write(str(int(ONLY[0]) if ONLY else len(parts)))
