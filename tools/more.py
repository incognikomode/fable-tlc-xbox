"""more.py <number> <addr>...: converts functions plus everything they call that is missing; sizes run to the next known start"""
import re,glob,bisect,subprocess,sys
K=set()
num=sys.argv[1]
for f in glob.glob('genf/recomp_0*.c'):
    if num in f: continue
    K|={int(x,16) for x in re.findall(r'^(?:static )?void (?:sub|game)_([0-9A-F]{8})\(void\)',open(f,encoding='utf-8',errors='replace').read(),re.M)}
want=[int(a,16) for a in sys.argv[2:]]
for r in range(8):
    S=sorted(K|set(want)); L=[f'{a:X}:{min(S[bisect.bisect_right(S,a)]-a,0x3000):X}' for a in sorted(want)]
    o=subprocess.run([sys.executable,'tools/piece.py',num,*L],capture_output=True,text=True); print(o.stdout.strip()[-300:],o.stderr[-300:]); m=re.search(r'nowhere: \[(.*?)\]',o.stdout)
    new=[int(x,16) for x in re.findall(r"'([0-9A-F]{8})'",m[1])] if m else []
    if not new: break
    want+=new
print(len(want),'functions')
