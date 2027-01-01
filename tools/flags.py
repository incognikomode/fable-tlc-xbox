"""flags.py: carries comparison results across jumps between functions (code the compiler cut in pieces); works on gen/, may run again"""
import re,glob
OP={'je':'_ea == _eb','jne':'_ea != _eb','jl':'(int32_t)_ea < (int32_t)_eb','jge':'(int32_t)_ea >= (int32_t)_eb','jle':'(int32_t)_ea <= (int32_t)_eb','jg':'(int32_t)_ea > (int32_t)_eb','jb':'_ea < _eb','jae':'_ea >= _eb','jbe':'_ea <= _eb','ja':'_ea > _eb','js':'(int32_t)(_ea - _eb) < 0','jns':'(int32_t)(_ea - _eb) >= 0'}
FN=re.compile(r'^(?:static )?void (?:sub_|old_)([0-9A-F]{8})\(void\)\n\{.*?^\}\n',re.S|re.M); USE=re.compile(r'\(_flags /\* (\w+):')
F={f:open(f,encoding='utf-8',errors='surrogateescape').read() for f in sorted(glob.glob('gen/recomp_0*.c'))}; S=set()
for t in F.values():
    if '(_flags /*' not in t: continue
    for m in FN.finditer(t):
        if any(k in OP for k in USE.findall(m[0])) or 'uint32_t _ea = g_fla' in m[0]: S.add(m[1])
SITE=re.compile(r'(?<!g_flb; )(?:g_seh_ebp = ebp; )?sub_([0-9A-F]{8})\(\); return;'); n=c=0
def last(b,i):   # what the last comparison before this place was
    k=b.rfind('_fa = (uint32_t)',0,i)
    if k<0: return None
    e=b.find('\n',b.find('\n',k)+1); e=min(e if e>0 else i,i); x=b[k:e]
    if '/* cmp' in x: return '(uint32_t)_fas','(uint32_t)_fbs'
    if '/* test' in x: return '((uint32_t)_fas & (uint32_t)_fbs)','0u'
    if '/* sub result' in x: return '((uint32_t)_fas + (uint32_t)_fbs)','(uint32_t)_fbs'
    return '(uint32_t)_fas','0u'
for f,t in F.items():
    out=[]; pos=0
    for m in FN.finditer(t):
        b=m[0]
        def site(k):
            global n
            if k[1] not in S or 'g_flb = ' in b[max(0,k.start()-70):k.start()]: return k[0]
            w=last(b,k.start())
            if not w: return k[0]
            n+=1; return f'g_fla = {w[0]}; g_flb = {w[1]}; '+k[0]
        if '_fas' in b: b=SITE.sub(site,b)
        if m[1] in S and '_ea = g_fla' not in b:
            b=b.replace('int _flags = 0;','int _flags = 0; uint32_t _ea = g_fla, _eb = g_flb; (void)_ea; (void)_eb;',1); b=USE.sub(lambda k:f'({OP[k[1]]} /* {k[1]}:' if k[1] in OP else k[0],b); b=b.replace('int _cf = 0;','int _cf = g_fla < g_flb;',1); c+=1
        out+=[t[pos:m.start()],b]; pos=m.end()
    s=''.join(out)+t[pos:]
    if s!=t:
        if 'extern uint32_t g_fla' not in s: j=s.index('#include'); j=s.index('\n',s.rindex('#include',0,s.find('void sub_')))+1; s=s[:j]+'extern uint32_t g_fla, g_flb;\n'+s[j:]
        open(f,'w',encoding='utf-8',errors='surrogateescape',newline='\n').write(s)
print(len(S),'readers;',n,'jumps carry their result,',c,'readers changed')
