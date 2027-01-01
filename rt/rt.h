// rt.h: what the parts of the runtime share. Guest = the converted 32-bit program; its addresses are offsets into one block of memory.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#define NOMINMAX
#include <windows.h>
extern "C" {
#include "recomp_cpu.h"
extern ptrdiff_t g_xbox_mem_offset; typedef void (*recomp_func_t)(void); recomp_func_t recomp_lookup(uint32_t va);
}
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
template <class T = void> inline T* P(u32 a) { return a ? (T*)(g_xbox_mem_offset + (uintptr_t)a) : nullptr; }
template <class T = u32> inline T& M(u32 a) { return *(T*)(g_xbox_mem_offset + (uintptr_t)a); }
inline u32 G(const void* p) { return p ? (u32)((uintptr_t)p - g_xbox_mem_offset) : 0; }   // host pointer into guest memory -> guest address
inline const char* S(u32 a) { return a ? P<char>(a) : ""; }
inline float F(u32 bits) { float f; memcpy(&f, &bits, 4); return f; }
double now(); void say(const char* f, ...); [[noreturn]] void die(const char* f, ...); const char* where(); [[noreturn]] void gameOver(int code);   // where: the guest return addresses on the stack
u32 galloc(u32 n, u32 align = 16); void gfree(u32 a); u32 gsize(u32 a);   // guest heap
u32 call(u32 va, std::initializer_list<u32> args);   // runs a guest function (stdcall or cdecl)
using Fn = u32 (*)(u32* a);
struct Import { const char* name; int args; Fn fn; };   // args: how many the function takes off the stack itself (-1: none, the caller does)
void add(const char* dll, const Import* t, int n); u32 method(const char* name, int args, Fn fn);   // method: a guest address for a COM method
template <int N> inline void add(const char* dll, const Import (&t)[N]) { add(dll, t, N); }
u32 makeVtable(const char* cls, const Import* t, int n);
std::wstring hostPath(const char* guest);   // a file name of the game -> where it really is
void initWin(); void initMsg(); void initInput(); void initD3D(); void initSound();
struct Pump { bool quit = false; }; bool pumpWindow(); extern HWND g_hwnd; extern int g_w, g_h; extern std::wstring g_game, g_save;
extern bool g_keys[256]; extern int g_mx, g_my; extern u32 g_wndproc, g_ghwnd; void frameDone();

#include <csetjmp>
struct Module { std::string name; u32 base, size, entry; bool up = false; std::vector<std::string> deps; }; Module* findModule(const char* name); Module* moduleAt(u32 a); void startModule(Module& m, bool fixed); u32 exportOf(Module& m, const char* name); bool isCode(u32 a); std::string placeOf(u32 a);
struct Task { u32 id = 0, start = 0, arg = 0, stackTop = 0, code = 259; recomp_cpu cpu{}; bool done = false, frozen = false; std::function<bool()> wait; u64 until = 0; jmp_buf out; u32 tls[128] = {}; }; extern thread_local Task* g_me;
bool block(std::function<bool()> cond, u32 ms); void yieldTurn(); Task* newTask(u32 start, u32 arg, u32 stack, bool frozen); [[noreturn]] void endTask(u32 code);
void initGdi(); void initMore(); int runGuest(const std::wstring& dir); u32 findImport(const char* dll, const char* name); extern bool g_trace;

u32 sysModule(const char*); const char* sysName(u32);
extern "C" { double clockUs(void); void clockSync(void); }
inline unsigned long long clockMs() { static const double base = (double)GetTickCount64() - clockUs() / 1000; return (unsigned long long)(base + clockUs() / 1000); }
