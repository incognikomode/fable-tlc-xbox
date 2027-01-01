"""pe.py: reads 32-bit Windows programs and libraries"""
import struct,os
class PE:
    def __init__(s,f):
        d=s.d=open(f,'rb').read(); s.name=os.path.basename(f).lower(); p=struct.unpack_from('<I',d,60)[0]; n,s.stamp=struct.unpack_from('<HI',d,p+6); o=s.opt=p+24; so=struct.unpack_from('<H',d,p+20)[0]
        s.entry,=struct.unpack_from('<I',d,o+16); s.base,=struct.unpack_from('<I',d,o+28); s.size,=struct.unpack_from('<I',d,o+56); s.linker=d[o+2:o+4]
        s.dirs=[struct.unpack_from('<2I',d,o+96+8*i) for i in range(16)]; s.im=bytearray(s.size); hs,=struct.unpack_from('<I',d,o+60); s.im[:hs]=d[:hs]; s.secs=[]
        for k in range(n):
            q=o+so+40*k; nm=d[q:q+8].rstrip(b'\0').decode('latin1'); vs,va,rs,ro=struct.unpack_from('<4I',d,q+8); fl,=struct.unpack_from('<I',d,q+36); vs=vs or rs; r=min(rs,vs); s.im[va:va+r]=d[ro:ro+r]; s.secs.append((nm,va,vs,r,fl))
    def u(s,a): return struct.unpack_from('<I',s.im,a)[0]
    def z(s,a): return s.im[a:s.im.index(0,a)].decode('latin1')
    def imports(s):
        i=s.dirs[1][0]; L=[]
        while i:
            t,_,_,N,F=struct.unpack_from('<5I',s.im,i); i+=20
            if not N: break
            t=t or F
            while (v:=s.u(t)): L.append((s.z(N).lower(),'#%d'%(v&65535) if v>>31 else s.z(v+2),F)); t+=4; F+=4
        return L
    def exports(s):
        i=s.dirs[0][0]; E={}
        if not i: return E
        b,nf,nn,af,an,ao=struct.unpack_from('<6I',s.im,i+16)
        for k in range(nf):
            r=s.u(af+4*k)
            if r: E['#%d'%(b+k)]=s.z(r) if i<=r<i+s.dirs[0][1] else r
        for k in range(nn): E[s.z(s.u(an+4*k))]=E['#%d'%(b+struct.unpack_from('<H',s.im,ao+2*k)[0])]
        return E
    def relocs(s):
        i,z=s.dirs[5]; e=i+z; R=[]
        while i<e:
            p,n=struct.unpack_from('<2I',s.im,i)
            if not n: break
            for k in range((n-8)//2):
                v,=struct.unpack_from('<H',s.im,i+8+2*k)
                if v>>12==3: R.append(p+(v&4095))
                elif v>>12: raise SystemExit(f'{s.name}: relocation type {v>>12}')
            i+=n
        return R
