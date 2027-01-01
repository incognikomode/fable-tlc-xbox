// oggwav.inc: the game unpacks its .ogg sounds into sfx\streamingCache as .wav files (2.6 GB in all). Here those files only seem to exist: they are decoded while they are read
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_STDIO
#pragma warning(push, 0)
#include "stb_vorbis.c"
#undef L
#undef R
#undef C
#pragma warning(pop)
namespace oggwav {
struct Wav { std::shared_ptr<std::vector<u8>> d; stb_vorbis* v = nullptr; int ch = 0, out = 0, side = 0; u32 frames = 0, at = 0; u64 pos = 0, size = 0; u8 head[44]; short left[4096 * 2]; };
static std::mutex m; static std::map<HANDLE, Wav*> open_; static std::map<std::string, std::weak_ptr<std::vector<u8>>> packed_; static u32 made;
static bool has(HANDLE h) { return (uintptr_t)h >> 40 == 0x6F; } static Wav* of(HANDLE h) { std::lock_guard g(m); auto i = open_.find(h); return i == open_.end() ? nullptr : i->second; }
// "...\streamingCache\Name[-Left|-Right].wav" -> "...\Name.ogg"
static bool source(const std::string& name, std::string& ogg, int& side) { std::string l = name; for (char& c : l) c = c == '/' ? '\\' : (char)tolower((u8)c); size_t k = l.rfind("\\streamingcache\\"); if (k == l.npos || l.size() < 4 || l.compare(l.size() - 4, 4, ".wav")) return false;
	std::string b = name.substr(k + 16, l.size() - 4 - k - 16), t = l.substr(k + 16, l.size() - 4 - k - 16); side = 0; if (t.size() > 5 && !t.compare(t.size() - 5, 5, "-left")) { side = 1; b.resize(b.size() - 5); } else if (t.size() > 6 && !t.compare(t.size() - 6, 6, "-right")) { side = 2; b.resize(b.size() - 6); } ogg = name.substr(0, k + 1) + b + ".ogg"; return true; }
static HANDLE make(const std::string& name) {
	std::string o; int side; if (!source(name, o, side)) return INVALID_HANDLE_VALUE; std::shared_ptr<std::vector<u8>> d; { std::lock_guard g(m); d = packed_[o].lock(); } if (!d) { d = std::make_shared<std::vector<u8>>(); if (!readWhole(hostPath(o.c_str()), *d)) return INVALID_HANDLE_VALUE; std::lock_guard g(m); packed_[o] = d; }
	int e = 0; stb_vorbis* v = stb_vorbis_open_memory(d->data(), (int)d->size(), &e, nullptr); if (!v) { say("sound %s cannot be read (%d)", o.c_str(), e); return INVALID_HANDLE_VALUE; } stb_vorbis_info i = stb_vorbis_get_info(v);
	Wav* w = new Wav; w->d = d; w->v = v; w->ch = std::min(i.channels, 2); w->side = side; w->out = side ? 1 : w->ch; w->frames = stb_vorbis_stream_length_in_samples(v); u32 n = w->frames * w->out * 2; w->size = 44ull + n; auto p = [&](int a, u32 x, int k) { memcpy(w->head + a, &x, k); };
	memcpy(w->head, "RIFF", 4); p(4, 36 + n, 4); memcpy(w->head + 8, "WAVEfmt ", 8); p(16, 16, 4); p(20, 1, 2); p(22, w->out, 2); p(24, i.sample_rate, 4); p(28, i.sample_rate * w->out * 2, 4); p(32, w->out * 2, 2); p(34, 16, 2); memcpy(w->head + 36, "data", 4); p(40, n, 4);
	HANDLE h = (HANDLE)(uintptr_t)(0x6F0000000000ull + 4 * ++made); std::lock_guard g(m); open_[h] = w; return h; }
static void frames(Wav* w, short* to, u32 n) {   // the next n frames, only the wanted side
	while (n) { u32 k = std::min(n, 4096u); int g = stb_vorbis_get_samples_short_interleaved(w->v, w->ch, w->left, (int)k * w->ch); if (g <= 0) { memset(to, 0, n * w->out * 2); w->at += n; return; }
		if (w->side && w->ch == 2) for (int i = 0; i < g; i++) to[i] = w->left[2 * i + w->side - 1]; else memcpy(to, w->left, g * w->ch * 2); to += g * w->out; n -= g; w->at += g; } }
static BOOL read(HANDLE h, void* b, u32 n, DWORD* got) { Wav* w = of(h); u8* o = (u8*)b; u32 g = 0; n = (u32)std::min<u64>(n, w->pos < w->size ? w->size - w->pos : 0);
	if (n && w->pos < 44) { u32 k = std::min<u32>(n, 44 - (u32)w->pos); memcpy(o, w->head + w->pos, k); g = k; w->pos += k; }
	const u32 f = w->out * 2; while (g < n) { u32 at = (u32)((w->pos - 44) / f), off = (u32)((w->pos - 44) % f); if (at != w->at) { if (at) stb_vorbis_seek(w->v, at); else stb_vorbis_seek_start(w->v); w->at = at; }
		if (off || n - g < f) { short t[2]; frames(w, t, 1); u32 k = std::min(f - off, n - g); memcpy(o + g, (u8*)t + off, k); g += k; w->pos += k; } else { u32 c = (n - g) / f; frames(w, (short*)(o + g), c); g += c * f; w->pos += c * f; } }
	if (got) *got = g; return TRUE; }
static BOOL seek(HANDLE h, LARGE_INTEGER d, LARGE_INTEGER* o, u32 how) { Wav* w = of(h); long long p = d.QuadPart + (how == 1 ? (long long)w->pos : how == 2 ? (long long)w->size : 0); if (p < 0) return FALSE; w->pos = p; if (o) o->QuadPart = p; return TRUE; }
static bool close(HANDLE h) { if (!has(h)) return false; Wav* w; { std::lock_guard g(m); auto i = open_.find(h); if (i == open_.end()) return false; w = i->second; open_.erase(i); } stb_vorbis_close(w->v); delete w; return true; }
}
