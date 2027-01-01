// core.cpp: guest memory, start-up, the bridge between the converted code and the Windows stand-ins
#include "rt.h"
extern "C" {
#include "recomp_types_simd.h"
}
#include <cstdarg>
#include <utility>
#include <malloc.h>
#include <algorithm>
#include <array>
#include <condition_variable>
#define g_stackTop (g_me ? g_me->stackTop : 0)
extern "C" {
ptrdiff_t g_xbox_mem_offset; RECOMP_TLS recomp_cpu g_cpu; RECOMP_TLS uint32_t g_hle_ltcg_esp, g_hle_ltcg_nargs, g_hle_ltcg_regs[6];
int g_force_return; uint32_t g_xbox_code_lo, g_xbox_code_hi, g_xbox_total_ram = 0xEFFF0000u; volatile int32_t g_guest_lock_waiters; volatile uint32_t g_icall_trace[16], g_icall_trace_idx; volatile uint64_t g_icall_count, g_icall_guard_hits, g_icall_guard_misses;
recomp_func_t recomp_lookup_manual(uint32_t) { return nullptr; } void recomp_guest_backedge_yield(void) { } int recomp_dispatch_init(void);
void recomp_stub_missing(uint32_t va) { die("a function that was not converted: %08X, %s", va, where()); }
void recomp_icall_fail_log(uint32_t va) { say("registers eax %X ecx %X edx %X ebx %X esi %X edi %X esp %X; at esi: %X %X %X", g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_esp, g_esi > 0x3F0000 && g_esi < 0x1E00000 ? M(g_esi - 4) : 0, g_esi > 0x3F0000 && g_esi < 0x1E00000 ? M(g_esi) : 0, g_esi > 0x3F0000 && g_esi < 0x1E00000 ? M(g_esi + 4) : 0); die("call to an unknown address %08X, %s", va, where()); }
void recomp_icall_not_code_log(uint32_t va, uint32_t) { die("call outside the program: %08X, %s", va, where()); }
}
struct Task; static FILE* s_log; static u64 s_t0; std::wstring g_game = L"game", g_save = L"save";
double now() { return clockUs() / 1e6; }
void say(const char* f, ...) { static std::recursive_mutex m; std::lock_guard l(m); static double t0 = now(); char b[2048]; va_list v; va_start(v, f); vsnprintf(b, sizeof b, f, v); va_end(v); if (!s_log) s_log = _wfopen((g_save + L"/log.txt").c_str(), L"w"); if (s_log) { fprintf(s_log, "%9.3f %s\n", now() - t0, b); fflush(s_log); } }
static std::vector<std::pair<u32, u32>> s_code; static std::vector<Module> s_mods; bool isCode(u32 v) { for (auto& p : s_code) if (v >= p.first && v < p.second) return true; return false; }
std::string placeOf(u32 v) { for (auto& m : s_mods) if (v >= m.base && v < m.base + m.size) { char b[64]; snprintf(b, 64, "%s:%X", m.name.substr(0, m.name.find('.')).c_str(), v); return b; } char b[16]; snprintf(b, 16, "%X", v); return b; }
const char* where() { static thread_local char b[900]; int k = 0; u32 e = g_esp; b[0] = 0; for (u32 i = 0; i < 900 && k < 800 && e + 4 * i < g_stackTop; i++) { u32 v = M(e + 4 * i); if (isCode(v) && (M<u8>(v - 5) == 0xE8 || M<u8>(v - 2) == 0xFF || M<u8>(v - 3) == 0xFF || M<u8>(v - 6) == 0xFF)) k += snprintf(b + k, sizeof b - k, " <- %s", placeOf(v).c_str()); } return b; }
bool g_diff;
void die(const char* f, ...) { char b[1500]; va_list v; va_start(v, f); vsnprintf(b, sizeof b, f, v); va_end(v); if (g_diff) RaiseException(0xE0000001, 0, 0, nullptr); say("STOP: %s", b); gameOver(3); }

// ---- guest heap: size classes above a bump pointer, header of 16 bytes in front ----
static std::mutex s_hm; static std::map<u32, std::vector<u32>> s_free; static u32 s_top = 0x02000000, s_commit = 0x02000000; static const u32 HEAP_END = 0x40000000;
static u32 cls(u32 n) { if (n <= 1024) return (n + 31) & ~31u; u32 s = 1024; while (s < n) s += s / 4 & ~15u; return s; }
u32 galloc(u32 n, u32 align) {
	std::lock_guard l(s_hm); u32 c = cls(n ? n : 1), a; auto& f = s_free[c];
	if (align <= 16 && !f.empty()) { a = f.back(); f.pop_back(); }
	else {
		a = (s_top + 16 + align - 1) & ~(align - 1); u32 e = a + c; if (e > HEAP_END) { std::map<u32, std::pair<u32, u32>> h; for (u32 q = 0x02000000 + 16; q + 16 < s_top;) { u32 z = M(q - 16); if (!z || (M(q - 8) != 0xA110CA7E && M(q - 8) != 0xF4EE0000)) { q += 16; continue; } auto& x = h[z]; (M(q - 8) == 0xA110CA7E ? x.first : x.second)++; q = ((q + z + 15) & ~15u) + 16; } std::vector<std::pair<u64, u32>> o; for (auto& [z, x] : h) o.push_back({ (u64)z * (x.first + x.second), z }); std::sort(o.rbegin(), o.rend()); for (size_t i = 0; i < o.size() && i < 10; i++) say("  blocks of %u: %u used, %u free", o[i].second, h[o[i].second].first, h[o[i].second].second); extern void gfxStats(); gfxStats(); die("the game's memory is full (%u wanted) %s", n, where()); } s_top = (e + 15) & ~15u;
		if (s_top > s_commit) { u32 z = (s_top - s_commit + 0xFFFFFF) & ~0xFFFFFFu; if (!VirtualAlloc(P(s_commit), z, MEM_COMMIT, PAGE_READWRITE)) die("no memory for the game (%u MB used)", s_commit >> 20); s_commit += z; }
	}
	M(a - 16) = c; M(a - 12) = n; M(a - 8) = 0xA110CA7E; return a;
}
void gfree(u32 a) { if (!a) return; std::lock_guard l(s_hm); if (M(a - 8) != 0xA110CA7E) { say("free of a block that is not ours: %08X", a); return; } M(a - 8) = 0xF4EE0000; s_free[M(a - 16)].push_back(a); }
u32 gsize(u32 a) { return M(a - 12); }

// ---- the bridge: every Windows function and COM method gets an address from 0xFE000000 on ----
static const char* s_only = getenv("FONLY");
std::atomic<int> g_askWhere; static std::vector<Import> s_tab; static std::map<std::string, u32> s_byName; static u64 s_calls[4096]; bool g_trace;
extern thread_local const char* g_now; static void bridge(int i) {
	const Import t = s_tab[i]; u32 e = g_esp;   // a copy: the call may add to the table and move it
	 s_calls[i]++; static double from = now() + (getenv("FTRACE") ? atof(getenv("FTRACE")) : 0); if (g_trace && now() > from && !strstr(t.name, "Heap") && !strstr(t.name, "CriticalS") && !strstr(t.name, "Interlocked") && !strstr(t.name, "QueryPerf") && (!s_only || strstr(t.name, s_only))) { std::string x; for (int k = 1; k < 4; k++) { u32 p = M(e + 4 * k), q = 0; if (p >= 0x400000 && p < 0x04000000 && ([&] { MEMORY_BASIC_INFORMATION m; return VirtualQuery(P(p), &m, sizeof m) && m.State == MEM_COMMIT && (p & 4095) < 4030; })()) while (q < 60 && M<u8>(p + q) >= 32 && M<u8>(p + q) < 127) q++; if (q > 3) x += " \"" + std::string(P<char>(p), q) + "\""; } if (!strstr(t.name, "Heap") && !strstr(t.name, "CriticalS") && !strstr(t.name, "Interlocked") && !strstr(t.name, "QueryPerf")) say("  %s(%08X %08X %08X)%s from %s", t.name, M(e + 4), M(e + 8), M(e + 12), x.c_str(), placeOf(M(e)).c_str()); }
	if (g_askWhere.load(std::memory_order_relaxed)) { g_askWhere = 0; say("thread %X in %s%s", g_me->id, t.name, where()); }
	g_now = t.name; u32 r = t.fn(P<u32>(e + 4)); g_eax = r; g_esp = e + 4 + (t.args > 0 ? 4 * t.args : 0);
}
template <int I> static void tramp() { bridge(I); }
template <int... I> static constexpr auto tramps(std::integer_sequence<int, I...>) { return std::array<recomp_func_t, sizeof...(I)>{ &tramp<I>... }; }
static const auto s_tramp = tramps(std::make_integer_sequence<int, 2048>{});
extern "C" recomp_func_t recomp_lookup_kernel(uint32_t va);
// small pieces the converter did not list as functions: some register loads, then a jump to a real function
static thread_local u32 s_thunk;
static u32 step(u32 a, bool run) { u8 b = M<u8>(a), c = M<u8>(a + 1); if (b >= 0xB8 && b <= 0xBF) { if (run) b == 0xB8 ? g_eax = M(a + 1) : b == 0xB9 ? g_ecx = M(a + 1) : b == 0xBA ? g_edx = M(a + 1) : 0; return b <= 0xBA ? 5 : 0; } if (b == 0x8D && c == 0x4D) { if (run) g_ecx = g_ebp + (int8_t)M<u8>(a + 2); return 3; } if (b == 0x8D && c == 0x8D) { if (run) g_ecx = g_ebp + M(a + 2); return 6; } if (b == 0x83 && c == 0xE9) { if (run) g_ecx -= (int8_t)M<u8>(a + 2); return 3; } if (b == 0x83 && c == 0xC1) { if (run) g_ecx += (int8_t)M<u8>(a + 2); return 3; } if (b == 0x81 && c == 0xE9) { if (run) g_ecx -= M(a + 2); return 6; } if (b == 0x81 && c == 0xC1) { if (run) g_ecx += M(a + 2); return 6; } if (b == 0x8B && c == 0x4D) { if (run) g_ecx = M(g_ebp + (int8_t)M<u8>(a + 2)); return 3; } if (b == 0x8B && c == 0x8D) { if (run) g_ecx = M(g_ebp + M(a + 2)); return 6; } if (b == 0x90) return 1; return 0; }
static void thunk() { u32 a = s_thunk; while (u32 n = step(a, true)) a += n; a += M<u8>(a) == 0xEB ? 2 + (int8_t)M<u8>(a + 1) : 5 + M(a + 1); recomp_func_t f = recomp_lookup(a); if (!f) f = recomp_lookup_kernel(a); if (!f) die("a small jump to an unknown address %08X", a); f(); }
static recomp_func_t smallJump(u32 va) { u32 a = va; while (u32 n = step(a, false)) a += n; u8 b = M<u8>(a); if (b != 0xE9 && b != 0xEB) return nullptr; s_thunk = va; return thunk; }
extern "C" recomp_func_t recomp_lookup_kernel(uint32_t va) {
	u32 i = (va - 0xFE000000u) / 4; if (va >= 0xFE000000u) return i < s_tab.size() ? s_tramp[i] : nullptr;
	if (va < 0x400000 || !isCode(va)) return nullptr; if (M<u8>(va) == 0xC3) return +[] { g_esp += 4; }; return smallJump(va); }
// calls through a pointer, from the fast code: a small cache of what was looked up before
extern "C" { u64 g_ic[4096]; extern char __ImageBase;
recomp_func_t recomp_ic_find(uint32_t va) { recomp_func_t f = va >= 0x401000 && va < g_xbox_code_hi ? recomp_lookup(va) : nullptr; if (!f) f = recomp_lookup_kernel(va); if (f && f != thunk) g_ic[(va ^ (va >> 12)) & 4095u] = (u64)va << 32 | (u32)((uintptr_t)f - (uintptr_t)&__ImageBase); return f; }
void recomp_ic_none(uint32_t va, uint32_t, int) { say("registers eax %X ecx %X edx %X ebx %X esi %X edi %X esp %X; at esi: %X %X %X", g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_esp, g_esi > 0x3F0000 && g_esi < 0x1E00000 ? M(g_esi - 4) : 0, g_esi > 0x3F0000 && g_esi < 0x1E00000 ? M(g_esi) : 0, g_esi > 0x3F0000 && g_esi < 0x1E00000 ? M(g_esi + 4) : 0); die("call to an unknown address %08X, %s", va, where()); } }
u32 method(const char* name, int args, Fn fn) { if (s_tab.size() >= 2048) die("too many stand-ins"); s_tab.push_back({ name, args, fn }); return 0xFE000000u + 4 * (u32)(s_tab.size() - 1); }
void add(const char* dll, const Import* t, int n) { for (int i = 0; i < n; i++) s_byName[std::string(dll) + "!" + t[i].name] = method(t[i].name, t[i].args, t[i].fn); }
u32 makeVtable(const char* cls, const Import* t, int n) { u32 v = galloc(4 * n); for (int i = 0; i < n; i++) { char* c = new char[96]; snprintf(c, 96, "%s::%s", cls, t[i].name); M(v + 4 * i) = method(c, t[i].args, t[i].fn); } return v; }
// the system libraries as something to look at: the start code of the game walks their lists of exports by hand
static std::string lower(std::string); static std::vector<std::pair<std::string, u32>> s_sys;
static void sysModules(u8* base) {
	std::map<std::string, std::vector<std::pair<std::string, u32>>> d; for (auto& [k, v] : s_byName) { size_t c = k.find('!'); if (k[c + 1] != '#') d[k.substr(0, c)].push_back({ k.substr(c + 1), v }); }
	u32 B = 0x20000; for (auto& [dll, l] : d) {
		VirtualAlloc(base + B, 0x10000, MEM_COMMIT, PAGE_READWRITE); s_sys.push_back({ dll, B });
		u32 n = (u32)l.size(), e = 0x200, f = 0x300, na = f + 4 * n, o = na + 4 * n, s = o + 2 * n; M(B) = 0x5A4D; M(B + 0x3C) = 0x80; M(B + 0x80) = 0x4550; *(u16*)(base + B + 0x98) = 0x10B; M(B + 0x80 + 0x50) = 0x10000; M(B + 0x80 + 0x74) = 16; M(B + 0x80 + 0x78) = e;
		auto str = [&](const char* c) { u32 at = s; strcpy((char*)base + B + s, c); s += (u32)strlen(c) + 1; return at; }; M(B + e + 12) = str(dll.c_str()); M(B + e + 16) = 1; M(B + e + 20) = n; M(B + e + 24) = n; M(B + e + 28) = f; M(B + e + 32) = na; M(B + e + 36) = o;
		for (u32 i = 0; i < n; i++) { M(B + f + 4 * i) = l[i].second - B; M(B + na + 4 * i) = str(l[i].first.c_str()); *(u16*)(base + B + o + 2 * i) = (u16)i; } M(B + 0x80 + 0x7C) = 0x100; B += 0x10000; if (s > 0x10000 || B >= 0x3F0000) die("too many stand-ins in %s", dll.c_str());
	}
}
u32 sysModule(const char* n) { std::string s = lower(n); if (s.find('.') == s.npos) s += ".dll"; for (auto& [d, b] : s_sys) if (d == s) return b; return 0; }
const char* sysName(u32 b) { for (auto& [d, x] : s_sys) if (x == b) return d.c_str(); return nullptr; }
u32 findImport(const char* dll, const char* name) { auto i = s_byName.find(std::string(dll) + "!" + name); return i == s_byName.end() ? 0 : i->second; }
static std::vector<std::string> s_missing; template <int> struct Miss { };
thread_local const char* g_now; static u32 missing(u32*) { die("a Windows function without a stand-in: %s, %s", g_now, where()); }
u32 call(u32 va, std::initializer_list<u32> args) {
	recomp_func_t f = recomp_lookup(va); if (!f) f = recomp_lookup_kernel(va); if (!f) die("callback to an unknown address %08X", va);
	recomp_cpu keep = g_cpu; u32 e = g_esp - 256; e &= ~15u; e -= 4 * (u32)args.size(); u32 k = 0; for (u32 v : args) M(e + 4 * k++) = v; e -= 4; M(e) = 0x00401000; g_esp = e; f(); u32 r = g_eax;
	g_cpu = keep; return r;
}
static LONG WINAPI crash(EXCEPTION_POINTERS* x) { if (g_diff) return EXCEPTION_CONTINUE_SEARCH;
	static bool in; auto& r = *x->ExceptionRecord; if (r.ExceptionCode < 0xC0000000 || r.ExceptionCode >= 0xD0000000 || in) return EXCEPTION_CONTINUE_SEARCH; in = true;
	HMODULE me = GetModuleHandleW(nullptr); u64 at = r.ExceptionInformation[1] - g_xbox_mem_offset;
	say("CRASH %08X at app+%llX, %s guest address %llX", (u32)r.ExceptionCode, (u64)r.ExceptionAddress - (u64)me, r.ExceptionInformation[0] ? "writing" : "reading", at);
	say("  eax %08X ecx %08X edx %08X ebx %08X esi %08X edi %08X esp %08X ebp %08X", g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_esp, g_ebp); say("  from%s", where());
	void* st[40]; int n = CaptureStackBackTrace(0, 40, st, nullptr); std::string s; for (int i = 0; i < n; i++) { char b[32]; snprintf(b, 32, " %llX", (u64)st[i] - (u64)me); s += b; } say("  host%s", s.c_str()); gameOver(4);
}
const char* standName(u32 v) { u32 i = (v - 0xFE000000u) / 4; return i < s_tab.size() ? s_tab[i].name : "?"; }
void countCalls() { std::vector<std::pair<u64, int>> v; for (size_t i = 0; i < s_tab.size(); i++) if (s_calls[i]) v.push_back({ s_calls[i], (int)i }); std::sort(v.rbegin(), v.rend()); std::string s; for (size_t i = 0; i < v.size() && i < 60; i++) s += " " + std::string(s_tab[v[i].second].name) + "=" + std::to_string(v[i].first); say("calls:%s", s.c_str()); }

// ---- modules: all parts lie in one image already; each is set up when it is first asked for ----
bool readWhole(const std::wstring&, std::vector<u8>&); static std::map<std::string, u32> s_exp;
static std::string lower(std::string s) { for (char& c : s) c = (char)tolower(c); size_t q = s.find_last_of("\\/"); if (q != s.npos) s = s.substr(q + 1); if (s.find('.') == s.npos) s += ".dll"; return s; }
Module* findModule(const char* n) { std::string s = lower(n); for (auto& m : s_mods) if (m.name == s) return &m; return nullptr; }
Module* moduleAt(u32 a) { for (auto& m : s_mods) if (a >= m.base && a < m.base + m.size) return &m; return nullptr; }
void startModule(Module& m, bool fixed) { if (m.up) return; m.up = true; for (auto& d : m.deps) if (Module* o = findModule(d.c_str())) startModule(*o, fixed); if (!m.entry || m.base == 0x400000) return; say("setting up %s", m.name.c_str()); if (!call(m.entry, { m.base, 1, fixed ? 1u : 0u })) say("%s did not want to start", m.name.c_str()); }
u32 exportOf(Module& m, const char* n) { auto i = s_exp.find(m.name + "!" + n); return i == s_exp.end() ? 0 : i->second; }
// ---- threads: every guest thread is a real one, but only the one that holds the turn runs; it gives the turn away only while it waits ----
static std::mutex s_tm; static std::condition_variable s_tc; static std::vector<Task*> s_tasks; static Task* s_turn; thread_local Task* g_me;
static bool ready(Task* t, u64 now) { return !t->done && !t->frozen && (!t->wait || t->wait() || now >= t->until); }
static void giveTo(Task* t) { Task* me = g_me; me->cpu = g_cpu; std::unique_lock l(s_tm); s_turn = t; s_tc.notify_all(); s_tc.wait(l, [&] { return s_turn == me; }); g_cpu = me->cpu; }
static Task* nextReady(u64 now) { size_t n = s_tasks.size(), at = 0; for (size_t i = 0; i < n; i++) if (s_tasks[i] == g_me) at = i; for (size_t i = 1; i < n; i++) { Task* t = s_tasks[(at + i) % n]; if (ready(t, now)) return t; } return nullptr; }
bool block(std::function<bool()> cond, u32 ms) { Task* me = g_me; if (cond && cond()) return true; u64 now = clockMs(); me->wait = cond ? cond : [] { return false; }; me->until = ms == INFINITE ? ~0ull : now + ms; bool ok;
	for (;;) { now = clockMs(); if (Task* t = nextReady(now)) giveTo(t); now = clockMs(); ok = me->wait(); if (ok || now >= me->until) break; if (!nextReady(now)) Sleep(1); } me->wait = nullptr; return ok; }
void yieldTurn() { if (Task* t = nextReady(clockMs())) { g_me->wait = nullptr; g_me->until = 0; giveTo(t); } }
static void tib(u32 at, u32 lo, u32 hi, u32 id) { memset(P(at), 0, 4096); M(at) = 0xFFFFFFFF; M(at + 4) = hi; M(at + 8) = lo; M(at + 0x18) = at; M(at + 0x20) = 4242; M(at + 0x24) = id; M(at + 0x30) = 0x11000; }
static DWORD WINAPI taskMain(void* p) { Task* me = (Task*)p; g_me = me; { std::unique_lock l(s_tm); s_tc.wait(l, [&] { return s_turn == me; }); } g_cpu = me->cpu; me->wait = nullptr; if (!setjmp(me->out)) { me->code = call(me->start, { me->arg }); } me->done = true; say("thread %u ends", me->id); { std::unique_lock l(s_tm); s_tasks.erase(std::find(s_tasks.begin(), s_tasks.end(), me)); } for (;;) { u64 now = clockMs(); Task* t = nullptr; for (Task* o : s_tasks) if (ready(o, now)) { t = o; break; } if (t) { std::unique_lock l(s_tm); s_turn = t; s_tc.notify_all(); return 0; } Sleep(1); } }
Task* newTask(u32 start, u32 arg, u32 stack, bool frozen) { static u32 id = 5000; Task* t = new Task; t->id = ++id; t->start = start; t->arg = arg; t->frozen = frozen; stack = std::max(stack, 0x40000u); u32 lo = galloc(stack + 4096), at = (lo + 4095) & ~4095u; t->cpu = g_cpu; tib(at, at + 4096, lo + stack + 4000, t->id); t->cpu.r_fs_base = at; t->cpu.r_esp = (lo + stack + 4000) & ~15u; t->stackTop = lo + stack + 4000; say("thread %u: %s, %u", t->id, placeOf(start).c_str(), arg); s_tasks.push_back(t); CreateThread(nullptr, 64 << 20, taskMain, t, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr); return t; }
void endTask(u32 code) { g_me->code = code; longjmp(g_me->out, 1); }

// ---- the converted code against the original: cases made by tools/diffgen.py ----
static int guarded(recomp_func_t f) { __try { f(); return 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return (int)GetExceptionCode(); } }
static bool close2(u32 x, u32 y) { if (x == y) return true; float a, b; memcpy(&a, &x, 4); memcpy(&b, &y, 4); if (a != a && b != b) return true; if (!(fabsf(a) < 1e30f) || !(fabsf(b) < 1e30f)) return false; if (fabsf(a) < 1e-30f && a != 0 && fabsf(b) > 1e-3f) return false; if (x < 0x800000 && y < 0x800000) return false; return fabsf(a - b) <= 2e-3f * (1.f + fabsf(a)) && (x >> 24) && (y >> 24); }
static void diffTest(const char* file, const std::vector<u8>& img) {
	std::vector<u8> d; std::string fs = file; if (!readWhole(std::wstring(fs.begin(), fs.end()), d)) die("no cases"); size_t p = 0; const u32 S = 0x1600000, SZ = 0x4000, SP = 0x1DFFE00; int n = 0, bad = 0, crashed = 0; g_diff = true; std::map<u32, u32> none; std::vector<u8> snap((u8*)P(0x3F0000), (u8*)P(0x3F0000) + img.size()); u32 tibw[1024]; memcpy(tibw, P(0x10000), 4096);
	auto U = [&](size_t at) { u32 v; memcpy(&v, &d[at], 4); return v; }; RecompXmm* X[8] = { &g_xmm0, &g_xmm1, &g_xmm2, &g_xmm3, &g_xmm4, &g_xmm5, &g_xmm6, &g_xmm7 };
	while (p + 8 < d.size()) {
		u32 f = U(p + 4); p += 8; std::vector<u32> want(SZ / 4); memcpy(want.data(), &d[p], SZ); memcpy(P(S), &d[p], SZ); p += SZ; memset(P(SP - 0x4000), 0, 0x4000); memcpy(P(SP), &d[p], 68); p += 68; memcpy(P(0x10000), tibw, 4096); M(0x10000) = ~0u;
		g_eax = U(p); g_ecx = U(p + 4); g_edx = U(p + 8); g_ebx = U(p + 12); g_esi = U(p + 16); g_edi = U(p + 20); g_ebp = g_seh_ebp = U(p + 24); g_esp = U(p + 28); p += 32; for (int i = 0; i < 8; i++, p += 16) memcpy(X[i], &d[p], 16);
		size_t rr = p; p += 32; size_t xx = p; p += 128; u32 sw = U(p); double st; memcpy(&st, &d[p + 4], 8); p += 12; u32 nc = U(p); p += 4; size_t ch = p; p += 8 * nc; std::vector<std::pair<u32, u32>> glob; for (u32 i = 0; i < nc; i++) { u32 a = U(ch + 8 * i), v = U(ch + 8 * i + 4); if (a >= S && a < S + SZ) want[(a - S) / 4] = v; else glob.push_back({ a, v }); }
		g_fp_top = 0; g_fp_control_word = 0x27F; g_df = 0; recomp_func_t fn = recomp_lookup(f); if (!fn) continue; n++; std::string e; char b[200]; int c = guarded(fn);
		if (c) { crashed++; snprintf(b, 200, " crash %X", c); e = b; }
		else {
			static const char* rn[] = { "eax", "ecx", "edx", "ebx", "esi", "edi", "ebp", "esp" }; u32 rv[] = { g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_ebp, g_esp };
			for (int i = 0; i < 8; i++) { if (i == 1 || i == 2 || (i == 0 && sw)) continue; u32 w = U(rr + 4 * i); if (!close2(rv[i], w)) { snprintf(b, 200, " %s %X not %X;", rn[i], rv[i], w); e += b; } }
			if (((g_fp_top & 7) != 0) != (sw != 0)) { snprintf(b, 200, " fp top %u not %u;", g_fp_top & 7, sw); e += b; } else if (sw) { double v = g_fp_stack[g_fp_top & 7]; if (!(fabs(v - st) <= 2e-3 * (1 + fabs(st))) && !(v != v && st != st) && fabs(st) < 1e300) { snprintf(b, 200, " st0 %g not %g;", v, st); e += b; } }
			int k = 0; for (u32 i = 0; i < SZ / 4 && k < 3; i++) if (!close2(M(S + 4 * i), want[i])) { k++; float x = M<float>(S + 4 * i), y; memcpy(&y, &want[i], 4); snprintf(b, 200, " [%X] %08X %g not %08X %g;", 4 * i, M(S + 4 * i), x, want[i], y); e += b; }
			k = 0; for (auto& [a, v] : glob) if (a >= 0x3F0000 && a < 0x3F0000 + snap.size() && k < 2 && !close2(M(a), v)) { k++; snprintf(b, 200, " global %X %08X not %08X;", a, M(a), v); e += b; }
		}
		if (!e.empty()) { bad++; say("DIFF %08X%s", f, e.c_str()); } if (c) memcpy(P(0x3F0000), snap.data(), snap.size()); else for (auto& [a, v] : glob) if (a >= 0x3F0000 && a + 4 <= 0x3F0000 + snap.size()) memcpy(P(a), &snap[a - 0x3F0000], 4);
	}
	say("DIFF total: %d cases, %d different, %d of them crashed", n, bad, crashed);
}

#include "snap.inc"
int runGuest(const std::wstring& dir) {
	AddVectoredExceptionHandler(1, crash); g_me = new Task; g_me->id = 4243; g_me->stackTop = 0x1E00000; s_tasks.push_back(g_me); s_turn = g_me;
	u8* base = (u8*)VirtualAlloc(nullptr, 0xF0000000ull, MEM_RESERVE, PAGE_READWRITE); if (!base) die("no address room for the game"); g_xbox_mem_offset = (ptrdiff_t)base;
	std::vector<u8> img; if (!readWhole(dir + L"/fable.xbe", img)) die("the game program is missing"); u32 n = (u32)img.size();
	if (0x3F0000 + n + 0x10000 > 0x1600000) die("the program reaches into the stack"); VirtualAlloc(base + 0x10000, 0x10000, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(base + 0x3F0000, n + 0x10000, MEM_COMMIT, PAGE_READWRITE); memcpy(base + 0x3F0000, img.data(), n); VirtualAlloc(base + 0x1600000, 0x800000, MEM_COMMIT, PAGE_READWRITE);
	auto text = [&](const wchar_t* f) { std::vector<u8> d; if (!readWhole(dir + L"/" + f, d)) die("a list of the program is missing"); return std::string(d.begin(), d.end()); };
	auto lines = [&](const std::string& t, auto f) { for (size_t i = 0; i < t.size();) { size_t j = t.find('\n', i); if (j == t.npos) j = t.size(); size_t e0 = j; if (j > i && t[j - 1] == '\r') j--; std::vector<std::string> w; for (size_t k = i; k < j;) { size_t q = std::min(t.find(' ', k), j); if (q > k) w.push_back(t.substr(k, q - k)); k = q + 1; } if (!w.empty()) f(w); i = e0 + 1; } };
	auto hex = [](const std::string& s) { return (u32)strtoul(s.c_str(), nullptr, 16); };
	lines(text(L"code.txt"), [&](auto& w) { s_code.push_back({ hex(w[0]), hex(w[1]) }); }); lines(text(L"modules.txt"), [&](auto& w) { s_mods.push_back({ w[0], hex(w[1]), hex(w[2]), hex(w[3]) }); }); lines(text(L"deps.txt"), [&](auto& w) { for (size_t i = 1; i < w.size(); i++) findModule(w[0].c_str())->deps.push_back(w[i]); }); lines(text(L"exports.txt"), [&](auto& w) { s_exp[w[0] + "!" + w[1]] = hex(w[2]); });
	g_xbox_code_lo = 0x401000; g_xbox_code_hi = 0x3F0000 + n; recomp_dispatch_init(); tib(0x10000, 0x1600000, 0x1E00000, 4243); M(0x11008) = 0x400000; g_fs_base = 0x10000; g_fp_control_word = 0x27F; g_esp = 0x1DFFF00;
	initWin(); initMsg(); initInput(); initD3D(); initSound(); initGdi(); initMore(); void initHm(); initHm(); int bad = 0; sysModules(base);
	lines(text(L"imports.txt"), [&](auto& w) { u32 a = findImport(w[0].c_str(), w[1].c_str()); if (!a) { std::string k = w[0] + "!" + w[1]; a = s_byName[k] = method(_strdup(k.c_str()), 0, missing); bad++; s_missing.push_back(k); } M(hex(w[2])) = a; });
	say("%d Windows functions, %d without a stand-in", (int)s_tab.size(), bad); for (size_t i = 0; i < s_missing.size(); i += 20) { std::string s; for (size_t j = i; j < std::min(i + 20, s_missing.size()); j++) s += " " + s_missing[j]; say("  no stand-in:%s", s.c_str()); }
	if (const char* c = getenv("DIFFTEST")) { diffTest(c, img); gameOver(0); }
	say("starting the game"); startModule(s_mods[0], true); call(s_mods[0].entry, {}); say("the game ended by itself"); gameOver(0);
}
extern "C" { void rt_die(const char* w, uint32_t a, uint32_t b) { die("%s: %08X %08X, %s", w, a, b, where()); } void rt_say(const char* w, uint32_t a, uint32_t b) { say("%s: %08X %08X", w, a, b); } void recomp_cxx_throw(uint32_t, uint32_t); }
void errorText(); void guestThrow(u32 o, u32 t) { if (getenv("EHDBG")) for (u32 r = M(g_fs_base), n = 0; r && r != ~0u && n < 24; r = M(r), n++) { u32 h = M(r + 4), fi = M<u8>(h) == 0xB8 ? M(h + 1) : 0; say("  frame %X: %X %02X..%02X, table %X %X, state %d, %u tries", r, h, M<u8>(h), M<u8>(h + 5), fi, fi ? M(fi) : 0, M(r + 8), fi ? M(fi + 12) : 0); } errorText(); recomp_cxx_throw(o, t); die("nobody catches a C++ exception, %s", where()); }

// a sampling profiler: where is the game's thread, about every millisecond?
void sampler(HANDLE t, double from, double secs, std::wstring out) {
	std::map<u64, int> h; int n = 0; Sleep((DWORD)(from * 1000)); u64 end = clockMs() + (u64)(secs * 1000); while (clockMs() < end) { Sleep(1); if (SuspendThread(t) == ~0u) { say("profile: no access %u", GetLastError()); return; } CONTEXT c = {}; c.ContextFlags = CONTEXT_CONTROL; BOOL ok = GetThreadContext(t, &c); ResumeThread(t); if (ok) h[c.Rip]++, n++; }
	FILE* f = _wfopen(out.c_str(), L"w"); u64 me = (u64)GetModuleHandleW(nullptr); for (auto& [a, k] : h) { MEMORY_BASIC_INFORMATION m = {}; VirtualQuery((void*)a, &m, sizeof m); u64 b = (u64)m.AllocationBase; char nm[260] = "?"; if (b == me) strcpy(nm, "me"); else if (m.Type == MEM_IMAGE) { GetModuleFileNameA((HMODULE)b, nm, 260); if (char* q = strrchr(nm, 92)) memmove(nm, q + 1, strlen(q)); } fprintf(f, "%s %llX %d\n", nm, a - b, k); } fclose(f); say("profile: %d samples", n);
}

void whoCalls() { say("  from%s", where()); }   // for looking up who asks for something slow
