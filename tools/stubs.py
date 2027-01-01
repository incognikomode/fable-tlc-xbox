"""stubs.py: tables of numbers that were read as code call functions that do not exist; they get a stand-in that stops the program (gen/fixes.c)"""
import re,glob
defd=set(); used=set()
for f in glob.glob('gen/recomp_*.c'):
    if 'stubs_unresolved' in f or 'dispatch' in f: continue
    t=open(f,encoding='utf-8',errors='replace').read(); defd|=set(re.findall(r'(?m)^void (sub_[0-9A-F]{8})\(void\)\s*(?:\{.*)?$',t)); used|=set(re.findall(r'\bsub_[0-9A-F]{8}\b',t))
m=sorted(used-defd); open('gen/fixes.c','w').write('#include <stdint.h>\nvoid rt_die(const char*, uint32_t, uint32_t);\n'+''.join(f'void {s}(void) {{ rt_die("a function that does not exist", 0x{s[4:]}u, 0); }}\n' for s in m)); print(len(m),'stand-ins')
