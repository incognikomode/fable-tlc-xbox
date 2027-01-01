"""seedfix.py: takes guessed function starts out of img/seeds.json that are only numbers or text: not on a multiple of 16 and either readable text or in the middle of running code. Runs in 6 parts at once."""
import json,capstone,bisect,multiprocessing as mp,collections,struct
B=0x3F0000; LO,HI=0x401000,0x122C8A8; pr=lambda c:32<=c<127
def part(a):
    vs,al=a; im=open('img/fable.xbe','rb').read(); md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32); r=[]
    for v in vs:   # runs through the code from the start before it: does a function really end right before v?
        b=v.to_bytes(4,'little')
        if (b[1]==0 and pr(b[0]) and pr(b[2])) or all(map(pr,b[:3])): r.append((v,0)); continue
        s=al[bisect.bisect_left(al,v)-1]; last=None
        for ad,sz,mn,_ in md.disasm_lite(im[s-B:v-B],s): last=(ad+sz,mn)
        r.append((v,int(last is not None and last[0]==v and last[1] in('ret','jmp','nop','int3'))))
    return r
if __name__=='__main__':
    S=[int(x['start'],16) for x in json.load(open('img/seeds.json'))]; im=open('img/fable.xbe','rb').read(); al=sorted(v for v in S if v%16==0); todo=[v for v in S if v%16 and LO<=v<HI]
    c=collections.Counter(); q=LO-B; e=HI-B   # how the really called functions lie
    while (q:=im.find(b'\xe8',q,e))>=0:
        t=B+q+5+struct.unpack_from('<i',im,q+1)[0]; q+=1
        if LO<=t<HI: c[t]+=1
    real=[t for t,n in c.items() if n>=3]; print('called three times or more:',len(real),'on a multiple of 16: %.1f %%'%(100*sum(t%16==0 for t in real)/len(real)))
    with mp.Pool(6) as p: R=[x for l in p.imap_unordered(part,[(todo[i::48],al) for i in range(48)]) for x in l]
    called={t for t in real}; D={v for v,k in R if not k and v not in called}; json.dump([{'start':f'0x{v:08X}'} for v in S if v not in D],open('img/seeds.json','w'),indent=0); print('looked at',len(todo),'dropped',len(D),'kept',len(todo)-len(D),'left',len(S)-len(D))
