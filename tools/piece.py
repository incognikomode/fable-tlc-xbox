"""piece.py <number> <address>[:<bytes>]...: converts single functions on their own (a few seconds) and joins them into gen/ as recomp_<number>.c"""
import json,struct,subprocess,sys,os,re,shutil
W=os.getcwd().replace('\\','/'); PY=sys.executable; B=0x3F0000; num=sys.argv[1]; L=[(int(a.split(':')[0],16),int(a.split(':')[1],16) if ':' in a else 0x400) for a in sys.argv[2:]]
b=bytearray(open('img/fable.xbe','rb').read()); ns=struct.unpack_from('<I',b,0x11C)[0]; j=json.load(open('img/fl_analysis.json'))
for k in range(ns): f,=struct.unpack_from('<I',b,0x4000+56*k); struct.pack_into('<I',b,0x4000+56*k,f&~4)
for s in j['sections']: s['executable']=False
for i,(a,n) in enumerate(L):   # one small code section per piece
    k=ns+i; nm=f'piece{i}'; struct.pack_into('<6I',b,0x4000+56*k,6,a,n,a-B,n,B+0xA000+32*k); b[0xA000+32*k:0xA000+32*k+32]=nm.encode().ljust(32,b'\0')
    j['sections'].append(dict(name=nm,virtual_addr=f'0x{a:08X}',virtual_size=n,raw_addr=f'0x{a-B:08X}',raw_size=n,flags='',writable=False,executable=True))
struct.pack_into('<I',b,0x11C,ns+len(L)); os.makedirs('img5',exist_ok=True); shutil.rmtree('gen5',ignore_errors=True); os.makedirs('gen5')
open('img5/fable.xbe','wb').write(b); json.dump(j,open('img5/fl_analysis.json','w')); json.dump([{'start':f'0x{a:08X}'} for a,_ in L],open('img5/seeds.json','w'))
def run(*a): subprocess.run([PY,'-m',*a],cwd='xboxrecomp',check=True,stdout=open('lift5.log','a'),stderr=subprocess.STDOUT)
D=W+'/work5'; X=W+'/img5/fable.xbe'
run('tools.disasm',X,'-o',D+'/disasm','--seed-functions',W+'/img5/seeds.json'); run('tools.func_id',X,'--functions',D+'/disasm/functions.json','--strings',D+'/disasm/strings.json','--xrefs',D+'/disasm/xrefs.json','-o',D+'/func_id')
run('tools.recomp',X,'--all','--split-lines','30000','--disasm-dir',D+'/disasm','--func-id-dir',D+'/func_id','-o',D+'/recomp','--icall-sites',D+'/recomp/icall_sites.json','--gen-dir',W+'/gen5','--game-name','Pieces')
import glob; t=''.join(open(f).read() for f in sorted(glob.glob('gen5/recomp_0*.c')) if re.search(r'recomp_\d+\.c$',f)); old=set(re.findall(r'^void sub_([0-9A-F]{8})\(void\)\n\{',open(f'gen/recomp_{num}.c').read(),re.M)) if os.path.exists(f'gen/recomp_{num}.c') else set(); fn=dict((m[1],m[0]) for m in re.finditer(r'^void sub_([0-9A-F]{8})\(void\)\n\{.*?^\}\n',t,re.S|re.M)); d=open('gen/recomp_dispatch.c').read(); ent=dict(re.findall(r'^(    \{ 0x([0-9A-F]{8})u, .*)$',d,re.M) and [(m[1],m[0]) for m in re.finditer(r'^    \{ 0x([0-9A-F]{8})u, .*$',d,re.M)])
redo=os.environ.get('REDO')   # REDO=1: replaces functions that were converted wrongly (cut off); the old body is renamed
if redo:
    for a in fn:
        if int(a,16) in [x for x,_ in L] and a in ent and a not in old:
            for g in ('gen','genf'):
                for f in glob.glob(g+'/recomp_0*.c'):
                    if f.replace('\\','/').endswith(f'recomp_{num}.c'): continue
                    c=open(f,encoding='utf-8',errors='replace').read(); k=f'\nvoid sub_{a}(void)\n{{'
                    if k in c: open(f,'w',encoding='utf-8',newline='\n').write(c.replace(k,f'\nstatic void old_{a}(void)\n{{')); print('replaced',a,'in',f)
new=[a for a in fn if (redo or a not in ent or a in old) and int(a,16) in [x for x,_ in L]]; head=t[:t.index('/**',10)] if '/**' in t[10:] else ''
head='#define RECOMP_GENERATED_CODE\n#include "recomp_funcs.h"\n' if 'recomp_funcs.h' not in head else head
decl=''.join(f'void {c}(void);\n' for c in sorted(set(re.findall(r'\bsub_[0-9A-F]{8}\b',''.join(fn[a] for a in new)))))
open(f'gen/recomp_{num}.c','w',newline='\n').write(head+decl+'\n'.join(fn[a] for a in new))
for a in new: ent[a]=f'    {{ 0x{a}u, (recomp_func_t)sub_{a} }},'
i=d.index('g_recomp_table[] = {')+len('g_recomp_table[] = {'); e=d.index('\n};',i); d=d[:i]+'\n'+'\n'.join(ent[a] for a in sorted(ent))+d[e:]; d=re.sub(r'(g_recomp_table_size = )\d+',lambda m:m[1]+str(len(ent)),d)
d=d.replace('static const recomp_entry_t g_recomp_table[]',''.join(f'void sub_{a}(void);\n' for a in new if a not in old)+'static const recomp_entry_t g_recomp_table[]',1); open('gen/recomp_dispatch.c','w',newline='\n').write(d)
miss=[c for c in re.findall(r'void sub_([0-9A-F]{8})',decl) if c not in ent and c not in fn]; print('added',len(new),'calls that lead nowhere:',miss)
shutil.copy(f'gen/recomp_{num}.c','genf/'); shutil.copy('gen/recomp_dispatch.c','genf/')
exec(open('tools/flatfix.py').read())
