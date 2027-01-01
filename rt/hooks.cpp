// hooks.cpp: the small, often called functions of the game's C library, done by the real one (tools/hooks.py puts them in place)
#include "rt.h"
#include <cmath>
#include <emmintrin.h>
extern "C" {
#include "recomp_types_simd.h"
}
#undef eax
#undef ecx
#undef edx
#undef esp
#undef ebx
#undef esi
#undef edi
#undef A
#define A(i) M(g_esp + 4 + 4 * (i))
#define T(i) P<char>(A(i))
#define W(i) P<wchar_t>(A(i))
#define HOOK(n, x) extern "C" void hook_##n(void) { g_eax = (u32)(x); g_esp += 4; }
static u32 at(const void* p) { return p ? (u32)((const u8*)p - P<u8>(0x10000) + 0x10000) : 0; }
HOOK(memcpy, (memmove(P(A(0)), P(A(1)), A(2)), A(0))) HOOK(memmove, (memmove(P(A(0)), P(A(1)), A(2)), A(0))) HOOK(memset, (memset(P(A(0)), (int)A(1), A(2)), A(0))) HOOK(memcmp, memcmp(P(A(0)), P(A(1)), A(2)))
HOOK(memchr, at(memchr(P(A(0)), (int)A(1), A(2)))) HOOK(strlen, strlen(T(0))) HOOK(strcmp, strcmp(T(0), T(1))) HOOK(strncmp, strncmp(T(0), T(1), A(2))) HOOK(strcpy, (strcpy(T(0), T(1)), A(0))) HOOK(strcat, (strcat(T(0), T(1)), A(0)))
HOOK(strncpy, (strncpy(T(0), T(1), A(2)), A(0))) HOOK(strchr, at(strchr(T(0), (int)A(1)))) HOOK(strrchr, at(strrchr(T(0), (int)A(1)))) HOOK(strstr, at(strstr(T(0), T(1)))) HOOK(wcslen, wcslen(W(0))) HOOK(wcscmp, wcscmp(W(0), W(1))) HOOK(wcscpy, (wcscpy(W(0), W(1)), A(0))) HOOK(wcscat, (wcscat(W(0), W(1)), A(0)))
HOOK(wcschr, at(wcschr(W(0), (wchar_t)A(1)))) HOOK(wcsncpy, (wcsncpy(W(0), W(1), A(2)), A(0)))
// number in xmm0 (and xmm1), result in xmm0
#define NUM(n, x) extern "C" void hook_d_##n(void) { double a = g_xmm0.d[0], b = g_xmm1.d[0]; (void)b; g_xmm0.d[0] = (x); g_esp += 4; }
#define NUMF(n, x) extern "C" void hook_f_##n(void) { float a = g_xmm0.f[0], b = g_xmm1.f[0]; (void)b; g_xmm0.f[0] = (x); g_esp += 4; }
NUM(acos, acos(a)) NUM(asin, asin(a)) NUM(atan, atan(a)) NUM(atan2, atan2(a, b)) NUM(cos, cos(a)) NUM(sin, sin(a)) NUM(tan, tan(a)) NUM(exp, exp(a)) NUM(log, log(a)) NUM(log10, log10(a)) NUM(pow, pow(a, b)) NUM(sqrt, sqrt(a))
NUMF(acos, acosf(a)) NUMF(asin, asinf(a)) NUMF(atan, atanf(a)) NUMF(cos, cosf(a)) NUMF(sin, sinf(a)) NUMF(tan, tanf(a)) NUMF(exp, expf(a)) NUMF(log, logf(a)) NUMF(log10, log10f(a)) NUMF(pow, powf(a, b))
// the plain functions (numbers on the stack) and the compiler's own (numbers on the FPU stack); result on the FPU stack
static double fcut(double v) { return (g_fp_control_word & 0x300) ? v : (double)(float)v; }
#define F1(n) extern "C" void hook_c_##n(void) { double a = *P<double>(g_esp + 4); g_fp_top = (g_fp_top + 7) & 7; g_fp_stack[g_fp_top] = n(a); g_esp += 4; } extern "C" void hook_i_##n(void) { double& a = g_fp_stack[g_fp_top & 7]; a = fcut(n(a)); g_esp += 4; }
#define F2(n) extern "C" void hook_c_##n(void) { double a = *P<double>(g_esp + 4), b = *P<double>(g_esp + 12); g_fp_top = (g_fp_top + 7) & 7; g_fp_stack[g_fp_top] = n(a, b); g_esp += 4; } extern "C" void hook_i_##n(void) { double b = g_fp_stack[g_fp_top & 7]; g_fp_top = (g_fp_top + 1) & 7; double& a = g_fp_stack[g_fp_top]; a = fcut(n(a, b)); g_esp += 4; }
F1(acos) F1(asin) F1(atan) F1(cos) F1(sin) F1(tan) F1(exp) F1(log) F1(log10) F1(sqrt) F1(floor) F1(ceil) F1(fabs) F1(cosh) F1(sinh) F1(tanh) F2(atan2) F2(pow) F2(fmod)
