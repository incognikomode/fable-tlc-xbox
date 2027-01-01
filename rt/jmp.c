/* jmp.c: setjmp/longjmp and C++ exceptions of the converted program (recomp_cxx.c of xboxrecomp does the searching) */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include "recomp_types.h"
extern void rt_die(const char *what, uint32_t a, uint32_t b); extern void rt_say(const char *what, uint32_t a, uint32_t b);
static __declspec(thread) struct { uint32_t va; uintptr_t sp; jmp_buf b; } s_j[256]; static __declspec(thread) int s_n;
jmp_buf *recomp_setjmp_slot(uint32_t va)
{
    int i; uintptr_t sp = (uintptr_t)_AddressOfReturnAddress();
    /* slots of functions that have returned lie below the present stack pointer */
    while (s_n && s_j[s_n - 1].sp < sp && s_j[s_n - 1].va != va) s_n--;
    for (i = 0; i < s_n; i++) if (s_j[i].va == va) { s_j[i].sp = sp; return &s_j[i].b; }
    if (s_n == 256) rt_die("too many setjmp buffers", va, 0);
    s_j[s_n].va = va; s_j[s_n].sp = sp; return &s_j[s_n++].b;
}
int recomp_guest_longjmp(uint32_t va, uint32_t value)
{
    int i;
    for (i = s_n - 1; i >= 0; i--) if (s_j[i].va == va) {
        g_ebx = MEM32(va + 4); g_edi = MEM32(va + 8); g_esi = MEM32(va + 12); g_esp = MEM32(va + 16) + 4; g_ebp = g_seh_ebp = MEM32(va);
        MEM32(g_fs_base) = MEM32(va + 24); g_eax = value ? value : 1; s_n = i + 1;
        longjmp(s_j[i].b, value ? (int)value : 1);
    }
    rt_die("longjmp to a buffer that was never set", va, value); return 0;
}
void recomp_int_divide_fault(uint32_t code) { rt_die("whole-number division by zero", code, 0); }
uint32_t xbox_GetMappedSize(void) { return 0x7FF00000u; }
void recomp_cxx_report_throw(uint32_t o, uint32_t t) { rt_say("C++ exception, object and type", o, t); }
#include "recomp_types_simd.h"
#undef xmm0
RECOMP_TLS uint32_t g_mxcsr = 0x1F80;
RECOMP_TLS RecompXmm g_xmm0, g_xmm1, g_xmm2, g_xmm3, g_xmm4, g_xmm5, g_xmm6, g_xmm7;
typedef union { uint64_t q; uint8_t ub[8]; } RecompMmx_;
RECOMP_TLS RecompMmx_ g_mm0, g_mm1, g_mm2, g_mm3, g_mm4, g_mm5, g_mm6, g_mm7;
void recomp_int3_reached(uint32_t va) { rt_die("int 3", va, 0); }
void recomp_unimpl(const char *text, uint32_t va) { static int n; if (n++ < 30) rt_say(text, va, 0); }
static uint32_t s_sticky; uint32_t recomp_eflags_push(void) { return 0x202u | (g_df ? 0x400u : 0) | s_sticky; } void recomp_eflags_pop(uint32_t f) { s_sticky = f & 0x240000u; g_df = (f & 0x400u) != 0; }
/* a processor with SSE2 and nothing newer */
void recomp_cpuid(uint32_t leaf, uint32_t sub, uint32_t o[4]) { (void)sub; o[0] = o[1] = o[2] = o[3] = 0; if (leaf == 0) { o[0] = 1; o[1] = 0x756E6547u; o[2] = 0x6C65746Eu; o[3] = 0x49656E69u; } else if (leaf == 1) { o[0] = 0x633; o[3] = 0x0780813Fu; } }
/* the processor's clock, as a steady 1 GHz */
// The clock: the processor's own counter, held in step with the system's. Asking the system costs about a microsecond on the Xbox, and games ask thousands of times per picture.
#include <intrin.h>
static struct { volatile unsigned long long tsc; volatile double us, per; } s_ck[2]; static volatile long s_cki = -1, s_ckl; static double s_us0; static unsigned long long s_tsc0;
static double sysUs(void) { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return (double)c.QuadPart / (double)f.QuadPart * 1e6; }
static void clockStart(void) { while (InterlockedExchange(&s_ckl, 1)) YieldProcessor(); if (s_cki < 0) { double u; s_us0 = sysUs(); s_tsc0 = __rdtsc(); do u = sysUs(); while (u < s_us0 + 20000); s_ck[0].tsc = s_tsc0; s_ck[0].us = s_us0; s_ck[0].per = (u - s_us0) / (double)(__rdtsc() - s_tsc0); s_cki = 0; } InterlockedExchange(&s_ckl, 0); }
double clockUs(void) { long i = s_cki; if (i < 0) { clockStart(); i = 0; } return s_ck[i & 1].us + (double)(long long)(__rdtsc() - s_ck[i & 1].tsc) * s_ck[i & 1].per; }
void clockSync(void)   // about once a second: go on from where we are, a little faster or slower, so that the difference is gone a second later
{
	static double last; double u = sysUs(), me = clockUs(); unsigned long long t = __rdtsc(); long i = s_cki; if (u < last + 1e6) return; last = u;
	double per = (u - s_us0) / (double)(t - s_tsc0), err = u - me; int n = (i + 1) & 1; s_ck[n].tsc = t; if (err > 50000 || err < -50000) { s_ck[n].us = u; s_ck[n].per = per; } else { s_ck[n].us = me; s_ck[n].per = per * (1 + err / 1e6); } MemoryBarrier(); s_cki = n;
}
uint64_t xbox_ReadTimeStampCounter(void) { return (uint64_t)(clockUs() * 1e3); }
uint32_t g_fla, g_flb;   /* flags handed from one piece of a function to the next */
uint32_t g_resW = 1920, g_resH = 1080;   /* the size of the game picture */
