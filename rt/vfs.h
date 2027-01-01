// vfs.h: the game's disc as one packed file, and its cache drive as one container file. Opening a file on a USB drive takes
// about a second on this console and the game opens hundreds, so both are opened once and everything else happens in here.
// Licensed under the GNU General Public License version 3, like the port.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <thread>
#include <memory>
#include <mutex>
#include <string>
#include <algorithm>
#include <vector>
namespace vfs {
static uint64_t smaller(uint64_t a, uint64_t b) { return a < b ? a : b; }
constexpr uint32_t CHUNK = 256 << 10;
struct File { std::wstring name; bool dir = false, ro = false, gone = false; uint64_t size = 0, at = 0; std::vector<uint32_t> chunks; FILETIME time = { }; uint32_t id = 0; HANDLE from = nullptr; };
using Ref = std::shared_ptr<File>;
struct Open { Ref f; std::wstring key, shown; uint64_t pos = 0; bool del = false; };
struct Find { std::vector<WIN32_FIND_DATAW> all; size_t next = 0; };
static std::mutex lock; static std::map<std::wstring, Ref> tree; static std::map<HANDLE, Open> open; static std::map<HANDLE, Find> finds;
static std::wstring disc, cache; static HANDLE store = INVALID_HANDLE_VALUE; static std::vector<uint32_t> freeChunks; static uint32_t chunks, ids; static FILETIME start;

static std::map<HANDLE, uint64_t> packSize;
static std::wstring low(const wchar_t* p) { if (!wcsncmp(p, L"\\\\?\\", 4)) p += 4; std::wstring w; for (; *p; p++) { wchar_t c = *p == L'/' ? L'\\' : (wchar_t)towlower(*p); if (c == L'\\' && !w.empty() && w.back() == c) continue; w += c; } while (w.size() > 3 && w.back() == L'\\') w.pop_back(); return w; }
static bool under(const std::wstring& w, const std::wstring& r) { return !r.empty() && !w.compare(0, r.size(), r) && (w.size() == r.size() || w[r.size()] == L'\\'); }
static bool mine(const std::wstring& w) { return under(w, disc) || under(w, cache); }
static std::wstring parent(const std::wstring& w) { size_t q = w.rfind(L'\\'); return q == std::wstring::npos ? L"" : w.substr(0, q); }
static std::wstring last(const wchar_t* p) { std::wstring w(p); while (!w.empty() && (w.back() == L'\\' || w.back() == L'/')) w.pop_back(); size_t q = w.find_last_of(L"\\/"); return q == std::wstring::npos ? w : w.substr(q + 1); }
static Ref add(const std::wstring& key, const std::wstring& name, bool dir) { auto f = std::make_shared<File>(); f->name = name; f->dir = dir; f->id = ++ids; f->time = start; tree[key] = f; return f; }

// The pack: "BFPK1\0\0\0", count, then per file: size, offset, length of the name, name (UTF-8, '/' between folders)
static bool mount(HANDLE h, const std::wstring& at) {
	disc = low(at.c_str()); GetSystemTimeAsFileTime(&start); auto get = [&](uint64_t o, void* p, DWORD n) { OVERLAPPED v = { }; v.Offset = (DWORD)o; v.OffsetHigh = (DWORD)(o >> 32); DWORD g = 0; return ReadFile(h, p, n, &g, &v) && g == n; };
	struct { char magic[8]; uint32_t count, bytes; } head; if (!get(0, &head, sizeof head) || memcmp(head.magic, "BFPK1", 6)) return false;
	{ LARGE_INTEGER z = {}; GetFileSizeEx(h, &z); packSize[h] = z.QuadPart; } std::vector<char> t(head.bytes); if (!get(sizeof head, t.data(), head.bytes)) return false;
	if (!tree.count(disc)) add(disc, last(disc.c_str()), true); const char* p = t.data();
	for (uint32_t i = 0; i < head.count; i++) {
		uint64_t size, off; uint32_t n; memcpy(&size, p, 8); memcpy(&off, p + 8, 8); memcpy(&n, p + 16, 4); p += 20;
		std::wstring w(MultiByteToWideChar(CP_UTF8, 0, p, (int)n, nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, p, (int)n, w.data(), (int)w.size()); p += n;
		std::wstring key = disc; size_t a = 0; for (size_t b; (b = w.find(L'/', a)) != std::wstring::npos; a = b + 1) { key += L"\\" + low(w.substr(a, b - a).c_str()); if (!tree.count(key)) { auto d = add(key, w.substr(a, b - a), true); d->ro = true; } }
		auto f = add(key + L"\\" + low(w.substr(a).c_str()), w.substr(a), false); f->ro = true; f->size = size; f->at = off; f->from = h;
	}
	return true;
}
static void cacheOn(HANDLE h, const std::wstring& at) { store = h; cache = low(at.c_str()); if (!start.dwHighDateTime) GetSystemTimeAsFileTime(&start); add(cache, last(at.c_str()), true); }

static bool io(HANDLE h, uint64_t at, void* p, DWORD n, bool write) { OVERLAPPED v = { }; v.Offset = (DWORD)at; v.OffsetHigh = (DWORD)(at >> 32); DWORD g = 0; return (write ? WriteFile(h, p, n, &g, &v) : ReadFile(h, p, n, &g, &v)) && g == n; }
static void shrink(File& f, uint64_t size) { const size_t keep = (size_t)((size + CHUNK - 1) / CHUNK); while (f.chunks.size() > keep) { if (f.chunks.back() != ~0u) freeChunks.push_back(f.chunks.back()); f.chunks.pop_back(); } if (size < f.size) f.size = size; }
static void grow(File& f, uint64_t size) { const size_t need = (size_t)((size + CHUNK - 1) / CHUNK); while (f.chunks.size() < need) { if (freeChunks.empty()) f.chunks.push_back(chunks++); else { f.chunks.push_back(freeChunks.back()); freeChunks.pop_back(); } } if (size > f.size) f.size = size; }
static void drop(const std::wstring& key) { auto i = tree.find(key); if (i == tree.end()) return; i->second->gone = true; bool used = false; for (auto& o : open) used |= o.second.f == i->second; if (!used) shrink(*i->second, 0); tree.erase(i); }
static bool hasChild(const std::wstring& key) { auto i = tree.lower_bound(key + L"\\"); return i != tree.end() && !i->first.compare(0, key.size() + 1, key + L"\\"); }
static DWORD missing(const std::wstring& k) { return tree.count(parent(k)) ? ERROR_FILE_NOT_FOUND : ERROR_PATH_NOT_FOUND; }

static HANDLE create(const wchar_t* p, DWORD access, DWORD how, DWORD flags) {
	const std::wstring k = low(p); std::lock_guard<std::mutex> l(lock); auto i = tree.find(k); const bool there = i != tree.end(); DWORD note = 0; Ref f = there ? i->second : nullptr;
	const bool write = access & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA);
	if (!there && (how == OPEN_EXISTING || how == TRUNCATE_EXISTING)) { SetLastError(missing(k)); return INVALID_HANDLE_VALUE; }
	if (there && how == CREATE_NEW) { SetLastError(ERROR_FILE_EXISTS); return INVALID_HANDLE_VALUE; }
	if (there && f->dir && !(flags & FILE_FLAG_BACKUP_SEMANTICS) || there && f->ro && !f->dir && (write || how == CREATE_ALWAYS || how == TRUNCATE_EXISTING) || !there && !under(k, cache)) { SetLastError(ERROR_ACCESS_DENIED); return INVALID_HANDLE_VALUE; }
	if (!there) { if (!tree.count(parent(k))) { SetLastError(ERROR_PATH_NOT_FOUND); return INVALID_HANDLE_VALUE; } f = add(k, last(p), false); GetSystemTimeAsFileTime(&f->time); }
	else if (how == CREATE_ALWAYS || how == TRUNCATE_EXISTING) { shrink(*f, 0); f->size = 0; note = ERROR_ALREADY_EXISTS; } else if (how == OPEN_ALWAYS) note = ERROR_ALREADY_EXISTS;
	HANDLE h = CreateEventW(nullptr, TRUE, TRUE, nullptr); open[h] = { f, k, p, 0, (flags & FILE_FLAG_DELETE_ON_CLOSE) != 0 }; SetLastError(note); return h;
}
static bool has(HANDLE h) { std::lock_guard<std::mutex> l(lock); return open.count(h) != 0; }
static bool close(HANDLE h) {
	{ std::lock_guard<std::mutex> l(lock); auto i = open.find(h); if (i == open.end()) return false; Open o = i->second; open.erase(i);
	  if (o.del && !o.f->gone && !o.f->ro && !(o.f->dir && hasChild(o.key))) { bool other = false; for (auto& q : open) other |= q.second.f == o.f; if (!other) drop(o.key); } else if (o.f->gone) { bool other = false; for (auto& q : open) other |= q.second.f == o.f; if (!other) shrink(*o.f, 0); } }
	CloseHandle(h); return true;
}
// ---- a cache for the packs: blocks of 32 KB kept in memory, the oldest leave first; a helper thread reads ahead ----
constexpr uint32_t BLOCK = 32 << 10;
struct Block { std::unique_ptr<char[]> d; uint64_t used = 0; int state = 0; };   // state: 0 being read, 1 ready, 2 failed
static std::mutex cl; static std::condition_variable cv, cwork; static std::map<std::pair<HANDLE, uint64_t>, std::shared_ptr<Block>> blocks; static uint64_t tick, cacheMax = 1536ull << 20;
static std::deque<std::pair<HANDLE, uint64_t>> ahead; static std::vector<std::pair<HANDLE, uint64_t>> trace; static bool tracing;
static std::atomic<uint64_t> nRead, nHit, nMiss, nAhead, usWait;
static uint64_t us() { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (uint64_t)((double)c.QuadPart * 1e6 / f.QuadPart); }
static std::shared_ptr<Block> start1(HANDLE h, uint64_t b) {   // under cl: a new block, to be filled by the caller
	auto n = std::make_shared<Block>(); n->used = ++tick; blocks[{ h, b }] = n;
	if (blocks.size() * BLOCK > cacheMax) { std::vector<uint64_t> u; for (auto& x : blocks) u.push_back(x.second->used); std::nth_element(u.begin(), u.begin() + u.size() / 8, u.end()); const uint64_t old = u[u.size() / 8]; for (auto i = blocks.begin(); i != blocks.end();) if (i->second->state && i->second->used < old) i = blocks.erase(i); else ++i; }   // the oldest eighth leaves
	return n;
}
static void fill(HANDLE h, uint64_t b, std::shared_ptr<Block> n) {
	std::unique_ptr<char[]> d(new char[BLOCK]); uint64_t z = packSize[h], a = b * BLOCK; DWORD k = a >= z ? 0 : (DWORD)smaller(BLOCK, z - a); bool ok = k && io(h, a, d.get(), k, false);
	{ std::lock_guard<std::mutex> g(cl); n->d = std::move(d); n->state = ok ? 1 : 2; } cv.notify_all();
}
static void helper() { for (;;) { std::pair<HANDLE, uint64_t> q; std::shared_ptr<Block> n; { std::unique_lock<std::mutex> g(cl); cwork.wait(g, [] { return !ahead.empty(); }); q = ahead.front(); ahead.pop_front(); if (blocks.count(q)) continue; n = start1(q.first, q.second); } nAhead++; fill(q.first, q.second, n); } }
static void wantBlocks(HANDLE h, uint64_t b, int n) { static bool on; { std::lock_guard<std::mutex> g(cl); for (int i = 0; i < n; i++) if ((b + i) * BLOCK < packSize[h] && !blocks.count({ h, b + i })) ahead.push_front({ h, b + i }); if (ahead.size() > 20000) ahead.resize(20000); } if (!on) { on = true; for (int i = 0; i < 4; i++) std::thread(helper).detach(); } cwork.notify_all(); }
static bool cached(HANDLE h, uint64_t at, char* p, DWORD n) {
	nRead++; if (n > 4u << 20) return io(h, at, p, n, false);
	while (n) {
		const uint64_t b = at / BLOCK; const DWORD o = (DWORD)(at % BLOCK), m = (DWORD)smaller(n, BLOCK - o); std::shared_ptr<Block> x; bool mineToFill = false;
		{ std::lock_guard<std::mutex> g(cl); auto i = blocks.find({ h, b }); if (i == blocks.end()) { x = start1(h, b); mineToFill = true; if (tracing) trace.push_back({ h, b }); } else { x = i->second; if (tracing && x->used < 2) trace.push_back({ h, b }); x->used = ++tick; } }
		if (mineToFill) { nMiss++; uint64_t t = us(); fill(h, b, x); usWait += us() - t; bool next; { std::lock_guard<std::mutex> g(cl); next = b && blocks.count({ h, b - 1 }); } if (next) wantBlocks(h, b + 1, 8); } else nHit++;
		if (!x->state) { uint64_t t = us(); std::unique_lock<std::mutex> g(cl); cv.wait(g, [&] { return x->state != 0; }); usWait += us() - t; }
		if (x->state != 1) return io(h, at, p, n, false); memcpy(p, x->d.get() + o, m); at += m; p += m; n -= m;
	}
	return true;
}
static BOOL transfer(HANDLE h, void* b, DWORD n, LPDWORD got, LPOVERLAPPED o, bool write) {
	if (got) *got = 0; std::vector<std::pair<uint64_t, DWORD>> parts; HANDLE from; DWORD done = 0;
	{ std::lock_guard<std::mutex> l(lock); auto i = open.find(h); if (i == open.end() || i->second.f->dir) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; } File& f = *i->second.f; uint64_t at = o ? (uint64_t)o->OffsetHigh << 32 | o->Offset : i->second.pos;
	  if (write) { if (f.ro) { SetLastError(ERROR_ACCESS_DENIED); return FALSE; } if (o && o->Offset == ~0u && o->OffsetHigh == ~0u) at = f.size; if (n) grow(f, at + n); }
	  else { if (at >= f.size) { if (o) { o->Internal = 0; o->InternalHigh = 0; if (n) { SetLastError(ERROR_HANDLE_EOF); return FALSE; } } return TRUE; } n = (DWORD)smaller(n, f.size - at); }
	  from = f.ro ? f.from : store; if (f.ro) parts.push_back({ f.at + at, n }); else for (uint64_t a = at, e = at + n; a < e; ) { const DWORD m = (DWORD)smaller(e - a, CHUNK - a % CHUNK); parts.push_back({ (uint64_t)f.chunks[(size_t)(a / CHUNK)] * CHUNK + a % CHUNK, m }); a += m; }
	  i->second.pos = at + n; }
	for (auto& p : parts) { if (!(!write && from != store ? cached(from, p.first, (char*)b + done, p.second) : io(from, p.first, (char*)b + done, p.second, write))) { static int said; if (said++ < 5) fprintf(stderr, "[VFS] %s error %lu\n", write ? "write" : "read", GetLastError()); return FALSE; } done += p.second; }
	if (got) *got = done; if (o) { o->Internal = 0; o->InternalHigh = done; if (o->hEvent) SetEvent(o->hEvent); } return TRUE;
}
// the blocks a start needed are remembered (pack number, block) and read first thing next time, in the order they lie on the disk
static void warm(const std::vector<HANDLE>& packs, const wchar_t* file, const wchar_t* file2) {
	FILE* f = _wfopen(file, L"rb"); if (!f) f = _wfopen(file2, L"rb"); if (f) { std::vector<std::pair<HANDLE, uint64_t>> v; uint32_t q[2]; while (fread(q, 4, 2, f) == 2 && v.size() < 40000) if (q[0] < packs.size()) v.push_back({ packs[q[0]], q[1] }); fclose(f); std::map<HANDLE, int> k; for (size_t i = 0; i < packs.size(); i++) k[packs[i]] = (int)i; std::sort(v.begin(), v.end(), [&](auto& a, auto& b) { return std::make_pair(k[a.first], a.second) < std::make_pair(k[b.first], b.second); }); { std::lock_guard<std::mutex> g(cl); for (auto& x : v) ahead.push_back(x); } if (!v.empty()) wantBlocks(v[0].first, v[0].second, 1); }
	std::lock_guard<std::mutex> g(cl); trace.clear(); tracing = true;
}
static void warmSave(const std::vector<HANDLE>& packs, const wchar_t* file) { std::lock_guard<std::mutex> g(cl); if (!tracing) return; tracing = false; if (FILE* f = _wfopen(file, L"wb")) { std::map<std::pair<HANDLE, uint64_t>, bool> d; for (auto& t : trace) if (!d[t]) { d[t] = true; for (uint32_t i = 0; i < packs.size(); i++) if (packs[i] == t.first) { uint32_t q[2] = { i, (uint32_t)t.second }; fwrite(q, 4, 2, f); } } fclose(f); } }
static BOOL seek(HANDLE h, LARGE_INTEGER d, PLARGE_INTEGER out, DWORD how) { std::lock_guard<std::mutex> l(lock); Open& o = open[h]; const int64_t p = d.QuadPart + (how == FILE_CURRENT ? (int64_t)o.pos : how == FILE_END ? (int64_t)o.f->size : 0); if (p < 0) { SetLastError(ERROR_NEGATIVE_SEEK); return FALSE; } o.pos = p; if (out) out->QuadPart = p; return TRUE; }
static uint64_t size(HANDLE h) { std::lock_guard<std::mutex> l(lock); return open[h].f->size; }
static BOOL resize(HANDLE h, int64_t to) { std::lock_guard<std::mutex> l(lock); Open& o = open[h]; if (o.f->ro) { SetLastError(ERROR_ACCESS_DENIED); return FALSE; } const uint64_t n = to < 0 ? o.pos : (uint64_t)to; if (n < o.f->size) shrink(*o.f, n); else grow(*o.f, n); return TRUE; }
static DWORD attrs(const File& f) { return f.dir ? FILE_ATTRIBUTE_DIRECTORY : f.ro ? FILE_ATTRIBUTE_READONLY : FILE_ATTRIBUTE_NORMAL; }
static BOOL info(const wchar_t* p, WIN32_FILE_ATTRIBUTE_DATA* d) { const std::wstring k = low(p); std::lock_guard<std::mutex> l(lock); auto i = tree.find(k); if (i == tree.end()) { SetLastError(missing(k)); return FALSE; } const File& f = *i->second; *d = { attrs(f), f.time, f.time, f.time, (DWORD)(f.size >> 32), (DWORD)f.size }; return TRUE; }
static BOOL infoByHandle(HANDLE h, LPBY_HANDLE_FILE_INFORMATION d) { std::lock_guard<std::mutex> l(lock); const File& f = *open[h].f; *d = { attrs(f), f.time, f.time, f.time, 0x42460001, (DWORD)(f.size >> 32), (DWORD)f.size, 1, 0, f.id }; return TRUE; }
static BOOL mkdir(const wchar_t* p) { const std::wstring k = low(p); std::lock_guard<std::mutex> l(lock); if (tree.count(k)) { SetLastError(ERROR_ALREADY_EXISTS); return FALSE; } if (!under(k, cache) || !tree.count(parent(k))) { SetLastError(under(k, cache) ? ERROR_PATH_NOT_FOUND : ERROR_ACCESS_DENIED); return FALSE; } add(k, last(p), true); return TRUE; }
static BOOL remove(const wchar_t* p, bool dir) { const std::wstring k = low(p); std::lock_guard<std::mutex> l(lock); auto i = tree.find(k); if (i == tree.end()) { SetLastError(missing(k)); return FALSE; } if (i->second->ro || i->second->dir != dir) { SetLastError(ERROR_ACCESS_DENIED); return FALSE; } if (dir && hasChild(k)) { SetLastError(ERROR_DIR_NOT_EMPTY); return FALSE; } drop(k); return TRUE; }
static BOOL rename(const std::wstring& from, const wchar_t* to, bool over) {   // under the lock
	const std::wstring k = low(to); auto i = tree.find(from); if (i == tree.end()) { SetLastError(ERROR_FILE_NOT_FOUND); return FALSE; } if (i->second->ro || !under(k, cache)) { SetLastError(ERROR_ACCESS_DENIED); return FALSE; } if (k == from) return TRUE; if (tree.count(k)) { if (!over) { SetLastError(ERROR_ALREADY_EXISTS); return FALSE; } drop(k); }
	std::vector<std::pair<std::wstring, Ref>> moved; for (auto q = tree.lower_bound(from); q != tree.end() && !q->first.compare(0, from.size(), from); ) if (under(q->first, from)) { moved.push_back({ k + q->first.substr(from.size()), q->second }); q = tree.erase(q); } else ++q;
	for (auto& m : moved) tree[m.first] = m.second; tree[k]->name = last(to); for (auto& o : open) if (under(o.second.key, from)) o.second.key = k + o.second.key.substr(from.size()); return TRUE;
}
static BOOL move(const wchar_t* a, const wchar_t* b, bool over) { std::lock_guard<std::mutex> l(lock); return rename(low(a), b, over); }
static BOOL setInfo(HANDLE h, FILE_INFO_BY_HANDLE_CLASS c, void* p) {
	if (c == FileEndOfFileInfo) return resize(h, ((FILE_END_OF_FILE_INFO*)p)->EndOfFile.QuadPart);
	std::lock_guard<std::mutex> l(lock); Open& o = open[h];
	if (c == FileDispositionInfo) { if (o.f->ro) { SetLastError(ERROR_ACCESS_DENIED); return FALSE; } if (o.f->dir && hasChild(o.key) && ((FILE_DISPOSITION_INFO*)p)->DeleteFile) { SetLastError(ERROR_DIR_NOT_EMPTY); return FALSE; } o.del = ((FILE_DISPOSITION_INFO*)p)->DeleteFile; return TRUE; }
	if (c == FileRenameInfo) { auto r = (FILE_RENAME_INFO*)p; const std::wstring to(r->FileName, r->FileNameLength / 2); return rename(o.key, to.c_str(), r->ReplaceIfExists); }
	return TRUE;   // times, attributes, allocation: nothing to keep
}
static bool match(const wchar_t* p, const wchar_t* s) { if (!*p) return !*s; if (*p == L'*') { while (*p == L'*') p++; if (!*p) return true; for (; *s; s++) if (match(p, s)) return true; return match(p, s); } return *s && (*p == L'?' || towlower(*p) == towlower(*s)) && match(p + 1, s + 1); }
static HANDLE findFirst(const wchar_t* p, LPWIN32_FIND_DATAW d) {
	const std::wstring k = low(p), dir = parent(k); std::wstring pat = k.substr(dir.size() + 1); if (pat == L"*.*") pat = L"*"; std::lock_guard<std::mutex> l(lock); auto t = tree.find(dir); if (t == tree.end() || !t->second->dir) { SetLastError(ERROR_PATH_NOT_FOUND); return INVALID_HANDLE_VALUE; }
	Find f; auto put = [&](const File& q, const wchar_t* n) { WIN32_FIND_DATAW w = { }; w.dwFileAttributes = attrs(q); w.ftCreationTime = w.ftLastAccessTime = w.ftLastWriteTime = q.time; w.nFileSizeHigh = (DWORD)(q.size >> 32); w.nFileSizeLow = (DWORD)q.size; wcsncpy_s(w.cFileName, n, _TRUNCATE); f.all.push_back(w); };
	if (pat == L"*") { put(*t->second, L"."); put(*t->second, L".."); }
	for (auto i = tree.lower_bound(dir + L"\\"); i != tree.end() && !i->first.compare(0, dir.size() + 1, dir + L"\\"); ++i) if (i->first.find(L'\\', dir.size() + 1) == std::wstring::npos && match(pat.c_str(), i->second->name.c_str())) put(*i->second, i->second->name.c_str());
	if (f.all.empty()) { SetLastError(ERROR_FILE_NOT_FOUND); return INVALID_HANDLE_VALUE; }
	*d = f.all[0]; f.next = 1; HANDLE h = CreateEventW(nullptr, TRUE, TRUE, nullptr); finds[h] = std::move(f); return h;
}
static int findNext(HANDLE h, LPWIN32_FIND_DATAW d) { std::lock_guard<std::mutex> l(lock); auto i = finds.find(h); if (i == finds.end()) return -1; if (i->second.next >= i->second.all.size()) { SetLastError(ERROR_NO_MORE_FILES); return 0; } *d = i->second.all[i->second.next++]; return 1; }
static bool findClose(HANDLE h) { { std::lock_guard<std::mutex> l(lock); if (!finds.erase(h)) return false; } CloseHandle(h); return true; }
static std::wstring path(HANDLE h) { std::lock_guard<std::mutex> l(lock); return open[h].shown; }
static HANDLE again(HANDLE h) { std::lock_guard<std::mutex> l(lock); Open o = open[h]; HANDLE n = CreateEventW(nullptr, TRUE, TRUE, nullptr); open[n] = o; return n; }
}
