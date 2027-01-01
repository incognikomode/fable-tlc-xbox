"""hooks.py: puts the real C library's functions (rt/hooks.cpp) in place of the converted ones, in gen/"""
import re,glob
E={}
for l in open('img/exports.txt'):
    m,n,a=l.split()
    if m=='msvcr71.dll': E[n]=int(a,16)
H={E[n]:'hook_'+n for n in 'memcpy memmove memset memcmp memchr strlen strcmp strncmp strcpy strcat strncpy strchr strrchr strstr wcslen wcscmp wcscpy wcscat wcschr wcsncpy'.split()}
for n in 'acos asin atan atan2 cos sin tan exp log log10 pow sqrt'.split():
    for k in ('_libm_sse2_%s_precise','__libm_sse2_%s'):
        if k%n in E: H[E[k%n]]='hook_d_'+n
    if '__libm_sse2_%sf'%n in E: H[E['__libm_sse2_%sf'%n]]='hook_f_'+n
for n in 'acos asin atan atan2 cos sin tan exp log log10 pow sqrt fmod floor ceil fabs cosh sinh tanh'.split():
    for k,h in ((n,'hook_c_'),('_CI'+n,'hook_i_')):
        if k in E: H[E[k]]=h+n
left=set(H); n=0
for f in glob.glob('gen/recomp_0*.c'):
    t=o=open(f,encoding='utf-8',errors='surrogateescape').read()
    for a,h in H.items():
        i=t.find(f'\nvoid sub_{a:08X}(void)\n{{')
        if i<0: continue
        e=t.index('\n}\n',i); t=t[:i]+f'\nvoid {h}(void);\nvoid sub_{a:08X}(void)\n{{\n    {h}();'+t[e:]; left.discard(a); n+=1
    if t!=o: open(f,'w',encoding='utf-8',errors='surrogateescape',newline='\n').write(t)
print(n,'replaced, not found:',[H[a] for a in left])
