"""chunks.py <first number>: functions that the compiler of the C library cut in pieces: every place that is jumped to from real code and is no function start becomes one, until nothing is open"""
import re,sys,glob,capstone,subprocess
B=0x3F0000; d=open('img/fable.xbe','rb').read(); md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32); md.detail=False
code=[tuple(int(x,16) for x in l.split()) for l in open('img/code.txt')]; inc=lambda v:any(a<=v<b for a,b in code)
BAD=set('in out insb insd outsb outsd outsw insw hlt iretd into arpl les lds bound popal pushal aaa aas aam aad daa das int int1 cli sti cmc retf lcall ljmp enter salc xlatb loop loopne jecxz sldt'.split())
def piece(x):
    return walk(x,0x400) or walk(x,0x40) or walk(x,0)
def walk(x,near):   # (size, far targets) or None when it is no code
    far=set(); top=x; a=x
    while a<x+0x6000:
        i=next(md.disasm(d[a-B:a-B+16],a),None)
        if i is None or i.mnemonic.split()[-1] in BAD or i.mnemonic=='add' and '[eax], al' in i.op_str: return None
        a+=i.size; m=i.mnemonic
        if m[0]=='j' and i.op_str.startswith('0x'):
            t=int(i.op_str,16)
            if not inc(t): return None
            if a<=t<x+0x6000 and t-a<near: top=max(top,t)
            else: far.add(t)
        if (m in('ret','jmp','int3') or m.endswith(' ret')) and a>top: return a-x,far
        if a==i.address: return None
    return None
have=set(int(x,16) for x in re.findall(r'\{ 0x([0-9A-F]{8})u',open('gen/recomp_dispatch.c').read()))
todo=[int(x,16) for x in re.findall(r'void sub_([0-9A-F]{8})',open('gen/fixes.c').read())]; P={}; bad=0
if len(sys.argv)>2:   # lists of functions inside the code of the C library: everything its address list points at
    import struct; sys.path.insert(0,'tools'); from pe import PE
    for l in open('img/modules.txt'):
        m,b=l.split()[:2]
        if m not in sys.argv[2:]: continue
        b=int(b,16); p=PE('mods/'+m); R={b+r for r in p.relocs()}; T=bytes(d[b-B:b-B+p.size]); jt=set()
        for g in re.finditer(rb'\xff\x24[\x85\x8d\x95\x9d\xad\xb5\xbd](....)',T,re.S):   # tables of labels inside one function: the converter reads them itself
            t=struct.unpack('<I',g[1])[0]
            while t in R: jt.add(t); t+=4
        n0=len(todo); todo+=[struct.unpack_from('<I',d,r-B)[0] for r in R-jt]; print(m,len(todo)-n0,'pointers,',len(jt),'labels left out')
    todo=[v for v in set(todo) if inc(v)]; print(len(todo),'places')
n=int(sys.argv[1])
def tables():   # jumps through a table to places outside of the function
    import struct; r=set()
    for f in glob.glob('gen/recomp_0*.c'):
        t=open(f,encoding='utf-8',errors='replace').read()
        if 'RECOMP_ITAIL' not in t: continue
        for fn in re.split(r'(?m)^(?=void sub_)',t):
            if 'RECOMP_ITAIL' not in fn: continue
            for m in re.finditer(r'\* 4 \+ 0x([0-9A-Fa-f]+)\)',fn):
                a=int(m[1],16)
                for k in range(600):
                    if not inc(a+4*k): break
                    v=struct.unpack_from('<I',d,a+4*k-B)[0]
                    if not inc(v) or abs(v-a)>0x60000: break
                    if v not in have and f'loc_{v:08X}: ;' not in fn: r.add(v)
    return r
if '-tables' in sys.argv: todo+=sorted(tables())
tried=set()
while todo:
    P={}; bad=0
    while todo:
        x=todo.pop()
        if x in P or x in have or x in tried: continue
        tried.add(x)
        p=piece(x)
        if not p: bad+=1; continue
        P[x]=p[0]
        todo+=[t for t in p[1] if t not in have and not(x<=t<x+p[0])]
    print(len(P),'pieces,',bad,'that are no code'); G=[]
    for a,z in sorted(P.items()):   # pieces that overlap go to different rounds
        for g in G:
            if len(g)<300 and a>=g[-1][0]+g[-1][1]: g.append((a,z)); break
        else: G.append([(a,z)])
    for g in G:
        r=subprocess.run([sys.executable,'tools/piece.py',f'{n:04d}']+[f'{a:X}:{s:X}' for a,s in g],capture_output=True,text=True); print(n,len(g),(r.stdout+r.stderr[-300:]).strip()[:60]); n+=1
    have|=set(P); subprocess.run([sys.executable,'tools/stubs.py'],stdout=subprocess.DEVNULL); todo=sorted(tables())+[int(x,16) for x in re.findall(r'void sub_([0-9A-F]{8})',open('gen/fixes.c').read())]; print('still open:',len(todo)); todo=[x for x in todo if x not in tried and x not in have and piece(x)]
