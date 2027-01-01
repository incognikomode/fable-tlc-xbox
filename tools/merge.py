"""merge.py: joins the program, its libraries and the runtime libraries into one flat image for the converter (img/fable.xbe), with sections, import list, module list and function starts"""
import sys,struct,json,re,collections; sys.path.insert(0,'tools'); from pe import PE
MODS='fable.exe msvcp71.dll msvcr71.dll'.split()
BASE=0x3F0000; P={m:PE('mods/'+m) for m in MODS}; at={}; a=0x400000
for m,p in P.items(): at[m]=a; a+=(p.size+0xFFFF)&~0xFFFF
END=a; im=bytearray(END-BASE); u=lambda v:struct.unpack_from('<I',im,v-BASE)[0]; w=lambda v,x:struct.pack_into('<I',im,v-BASE,x)
ex={m:p.exports() for m,p in P.items()}; S=[]; code=[]; sites=[]
for m,p in P.items():
    b=at[m]; im[b-BASE:b-BASE+p.size]=p.im; d=(b-p.base)&0xFFFFFFFF; stem=m.split('.')[0]
    if d and not p.relocs() and m!='fable.exe': raise SystemExit(m+' cannot be moved')
    for r in p.relocs(): v=(u(b+r)+d)&0xFFFFFFFF; w(b+r,v); sites.append((b+r,v))
    for n,va,vs,rs,fl in p.secs:
        if n=='.reloc': continue
        x=bool(fl&0x20000000); nm=(n if m=='fable.exe' else stem+n); S.append((nm,b+va,vs,rs,bool(fl>>31),x))
        if x: code.append((b+va,b+va+vs))
# the exe has no address list: every dword that points into code, from its data and from push/mov instructions
b=at['fable.exe']; tx=next(s for s in S if s[0]=='.text')
exe=[]; MOV=bool(P['fable.exe'].relocs())
for nm,va,vs,rs,wr,x in ([] if MOV else S):
    if va>=b+P['fable.exe'].size: break
    if x or nm=='.rsrc': continue
    for q in range(va,va+rs-3,4):
        v=u(q)
        if tx[1]<=v<tx[1]+tx[2]: exe.append((q,v))
t0=tx[1]; T=b'' if MOV else bytes(im[t0-BASE:t0-BASE+tx[2]])
for g in re.finditer(rb'[\x68\xb8-\xbf]|\xc7(?:[\x00-\x03\x06\x07]|[\x40-\x43\x45-\x47].|\x44..|\x84.....|[\x80-\x83\x85-\x87]....|\x05....)',T,re.S):
    q=t0+g.end()
    if q+4<=t0+len(T):
        v=u(q)
        if t0<=v<t0+len(T): exe.append((q,v))
# imports: between the parts directly, the rest through the list
isx=lambda v:any(l<=v<h for l,h in code)
# imports: between the parts directly, the rest through the list
imp=[]; dirn={}; fslot={}
for m,p in P.items():
    for dl,n,sl in p.imports():
        q=dl; s=at[m]+sl
        if q in P: v=at[q]+ex[q][n]; w(s,v); fslot[s]=v if isx(v) else None
        else: w(s,0); imp.append((dl,n,s))
# call [slot] / jmp [slot] -> direct, then calls to jump stubs -> the function itself
n1=n2=0; stub={}
for l,h in code:
    T=bytes(im[l-BASE:h-BASE])
    for g in re.finditer(rb'\xff[\x15\x25]',T):
        q=l+g.start()
        if q+6>h: continue
        v=fslot.get(u(q+2))
        if v:
            k=T[g.start()+1]; im[q-BASE:q-BASE+6]=bytes([0xE8 if k==0x15 else 0xE9])+struct.pack('<i',v-q-5)+b'\x90'; n1+=1
            if k==0x25: stub[q]=v
for q in list(stub):
    while stub[q] in stub: stub[q]=stub[stub[q]]
for l,h in code:
    T=bytes(im[l-BASE:h-BASE])
    for g in re.finditer(rb'[\xe8\xe9]',T):
        q=l+g.start()
        if q in stub or q+5>h: continue
        t=(q+5+struct.unpack_from('<i',im,q+1-BASE)[0])
        if t in stub: w(q+1,(stub[t]-q-5)&0xFFFFFFFF); n2+=1
# 'rep ret' of the stack check is an ordinary return; the C++ library's spin lock has nobody to wait for (one thread runs at a time)
import re as _r; k=0
for g in list(_r.finditer(rb'\x3b\x0d....\x75\x02\xf3\xc3',bytes(im),_r.S)): im[g.end()-2:g.end()]=b'\xc3\x90'; k+=1
# exception tables: their code pointers are pieces inside functions, not function starts
skip=set(); fi=0; HA=set()
for k in range(0,len(im)-28,4):
    if im[k+1:k+4]==b'\x05\x93\x19' and im[k] in (0x20,0x21,0x22):
        ms,um,nt,tm=struct.unpack_from('<4I',im,k+4)
        if ms>5000 or nt>500 or not BASE<=um<END: continue
        fi+=1
        for s in range(ms): skip.add(um+8*s+4)
        for t in range(nt):
            c,ha=struct.unpack_from('<2I',im,tm+20*t+12-BASE)
            for z in range(c): skip.add(ha+16*z+12); HA.add(u(ha+16*z+12))
sc=0
for l,h in code:
    for g in re.finditer(rb'\x68(....)\x68(....)\x64\xa1\0\0\0\0',bytes(im[l-BASE:h-BASE]),re.S):
        t=struct.unpack('<I',g[1])[0]; n=0
        if not BASE<=t<END: continue
        while t+12<=END and (u(t)==0xFFFFFFFF or u(t)<n) and isx(u(t+8)) and (u(t+4)==0 or isx(u(t+4))): skip.update((t+4,t+8)); t+=12; n+=1
        sc+=n
import bisect
HL=sorted(HA); cont=0
def goesOn(q):
    if im[q-BASE-1]!=0xB8 or im[q+4-BASE]!=0xC3: return False
    i=bisect.bisect(HL,q)-1; return i>=0 and q-HL[i]<0x800 and abs(u(q)-q)<0x20000
seeds=collections.defaultdict(set); names={}; sv=dict(sites)
for m,p in P.items():
    if p.entry: seeds[at[m]+p.entry].add('entry')
    for n,v in ex[m].items():
        if isinstance(v,int) and isx(at[m]+v):
            seeds[at[m]+v].add('export')
            if n[0]!='#': names[at[m]+v]=m.split('.')[0]+'!'+n
for q,v in sites:
    if not isx(v) or q in skip: continue
    if not isx(q): seeds[v].add('data'); continue
    if goesOn(q): cont+=1; continue   # where a function goes on after a catch block: not a start of its own
    c=im[q-BASE-8:q-BASE]
    if q+4 in sv and isx(sv[q+4]) or q-4 in sv and not(c[-6]==0xC7 and c[-5]==5): continue   # a jump table
    if c[-1]==0x68 or 0xB8<=c[-1]<=0xBF or c[-2]==0xC7 or c[-3]==0xC7 or c[-4]==0xC7 or c[-6]==0xC7 or c[-7]==0xC7: seeds[v].add('code')
def plausible(v):
    c=im[v-BASE-5:v-BASE]; return c[-1] in(0xCC,0x90,0xC3) or c[-3]==0xC2 or c[-5]==0xE9 or c[-2]==0xEB
e=0
for q,v in exe:
    if q not in skip and v not in seeds and plausible(v) and not goesOn(q): seeds[v].add('exe'); e+=1
print(cont,'places after catch blocks'); print(f'image {BASE:X}-{END:X}, {len(S)} sections, {n1} direct calls, {n2} calls past stubs, {len(stub)} stubs, {fi} exception tables, {sc} scope entries, {len(seeds)} function starts ({e} guessed), {len(imp)} Windows imports')
hd=bytearray(0x10000); Q=lambda o,*v:struct.pack_into('<%dI'%len(v),hd,o,*v); hd[:4]=b'XBEH'; ep=at['fable.exe']+P['fable.exe'].entry
Q(0x104,BASE,0x1000,len(im),0x178); Q(0x118,BASE+0x200,len(S),BASE+0x400); Q(0x128,ep^0xA8FC57AB); Q(0x158,(BASE+0xFF0)^0x5B6D40B6); Q(0x200,0x1EC,0,0x484D3437)
for k,(nm,va,vs,rs,wr,x) in enumerate(S): Q(0x4000+56*k,(1 if wr else 0)|(4 if x else 0)|2,va,vs,va-BASE,rs,BASE+0xA000+32*k); hd[0xA000+32*k:0xA000+32*k+len(nm)]=nm.encode()
Q(0x11C+4,0); Q(0x120,BASE+0x4000)
im[:0x10000]=hd; open('img/fable.xbe','wb').write(im)
json.dump(dict(title='uru',title_id='0x484D3437',type='retail',build_date='',xdk_version=0,build_path='',base_address=f'0x{BASE:08X}',image_size=len(im),entry_point=f'0x{ep:08X}',kernel_thunk_addr=f'0x{BASE+0xFF0:08X}',sections=[dict(name=n,virtual_addr=f'0x{v:08X}',virtual_size=s,raw_addr=f'0x{v-BASE:08X}',raw_size=r,flags='',writable=wr,executable=x) for n,v,s,r,wr,x in S],libraries=[],kernel_imports=[],tls=None),open('img/fl_analysis.json','w'),indent=1)
json.dump([{'start':f'0x{v:08X}'} for v in sorted(seeds)],open('img/seeds.json','w'),indent=0); json.dump({f'{v:08X}':n for v,n in names.items()},open('img/names.json','w'),indent=0)
open('img/imports.txt','w').write(''.join(f'{a} {b} {c:X}\n' for a,b,c in imp))
with open('img/modules.txt','w') as f:
    for m,p in P.items(): f.write(f'{m} {at[m]:X} {p.size:X} {at[m]+p.entry if p.entry else 0:X}\n')
with open('img/exports.txt','w') as f:
    for m in P:
        for n,v in ex[m].items():
            if isinstance(v,int): f.write(f'{m} {n} {at[m]+v:X}\n')
with open('img/deps.txt','w') as f:
    for m,p in P.items(): f.write(m+' '+' '.join(dict.fromkeys('msvcrt.dll' if d=='crtdll.dll' else d for d,_,_ in p.imports() if d in P or d=='crtdll.dll'))+'\n')
open('img/code.txt','w').write(''.join(f'{a:X} {b:X}\n' for a,b in code))
