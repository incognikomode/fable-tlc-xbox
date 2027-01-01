// film.cpp: the films (WMV). The game builds a DirectShow graph with its own "texture renderer" at the end; here Media Foundation decodes and every picture goes into that renderer the way DirectShow would do it
#include "rt.h"
#include <deque>
#include <vector>
#include <map>
#include <memory>
#include <thread>
#include <mutex>
#include <atomic>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")
#define FN [](u32* a) -> u32
static u32 one(u32*) { return 1; } static u32 zero(u32*) { return 0; }
template<class T> static void drop(T*& p) { if (p) p->Release(); p = nullptr; }
struct Pic { double t; std::vector<u8> d; };
struct Film { std::string name; int ref = 1; u32 id = 0, filter = 0, mem = 0, mt = 0, sample = 0; int w = 0, h = 0; long stride = 0; bool sound = false, empty = false, told = false; double len = 0;
	IMFSourceReader* rd = nullptr; std::thread th; std::mutex m; std::deque<Pic> pics; std::deque<float> snd; std::atomic<bool> stop{ false }, end{ false }; double seek = -1; int turn = 0;
	bool run = false, primed = false; double pos = 0, base = 0, last = 0; long vol = 0; int shown = 0, late = 0;
	double t() { return run && primed ? clockUs() / 1e6 - base : pos; }
	~Film() { stop = true; if (th.joinable()) th.join(); drop(rd); if (mem) gfree(mem); if (mt) gfree(mt); } };
static std::map<u32, std::shared_ptr<Film>> s_f; static std::mutex s_fm; static u32 s_id;
bool packFile(const std::wstring&, std::vector<u8>&);
static bool open(Film& f, const std::wstring& path) {
	static bool up = [] { return SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE)); }(); if (!up) { say("films: Media Foundation is missing"); return false; }
	IMFAttributes* at = nullptr; MFCreateAttributes(&at, 2); at->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE); HRESULT hr; std::vector<u8> d;
	if (packFile(path, d)) { IStream* st = nullptr; IMFByteStream* bs = nullptr; HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, d.size()); if (!g) return false; memcpy(GlobalLock(g), d.data(), d.size()); GlobalUnlock(g); hr = CreateStreamOnHGlobal(g, TRUE, &st); if (SUCCEEDED(hr)) hr = MFCreateMFByteStreamOnStream(st, &bs);
		if (SUCCEEDED(hr)) { IMFAttributes* ba = nullptr; if (SUCCEEDED(bs->QueryInterface(IID_PPV_ARGS(&ba)))) { ba->SetString(MF_BYTESTREAM_CONTENT_TYPE, path.ends_with(L".mp4") ? L"video/mp4" : L"video/x-ms-wmv"); drop(ba); } hr = MFCreateSourceReaderFromByteStream(bs, at, &f.rd); } drop(bs); drop(st); }
	else hr = MFCreateSourceReaderFromURL(path.c_str(), at, &f.rd);
	drop(at); if (FAILED(hr)) { say("film %s: cannot be opened (%08X)", f.name.c_str(), (u32)hr); return false; }
	IMFMediaType* t = nullptr; MFCreateMediaType(&t); t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32); hr = f.rd->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, t); drop(t); if (FAILED(hr)) { say("film %s: no decoder for the picture (%08X)", f.name.c_str(), (u32)hr); return false; }
	if (FAILED(f.rd->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, &t))) return false; UINT32 w = 0, h = 0, s = 0; MFGetAttributeSize(t, MF_MT_FRAME_SIZE, &w, &h); f.w = w; f.h = h; if (SUCCEEDED(t->GetUINT32(MF_MT_DEFAULT_STRIDE, &s))) f.stride = (long)s; else f.stride = (long)w * 4; drop(t);
	MFCreateMediaType(&t); t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); t->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float); t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2); t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 32); t->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 8); t->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 384000);
	hr = f.rd->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, t); drop(t); f.sound = SUCCEEDED(hr);
	PROPVARIANT v; PropVariantInit(&v); if (SUCCEEDED(f.rd->GetPresentationAttribute((DWORD)MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &v))) f.len = v.uhVal.QuadPart / 1e7; PropVariantClear(&v);
	say("film %s: %dx%d, %.1f s, sound %s, stride %ld", f.name.c_str(), f.w, f.h, f.len, f.sound ? "yes" : "no", f.stride); return f.w > 0 && f.h > 0; }
static void work(Film* f) {   // reads ahead: at most ten pictures, but always enough sound
	CoInitializeEx(nullptr, COINIT_MULTITHREADED); int turn = 0;
	while (!f->stop) {
		{ std::unique_lock l(f->m); if (f->seek >= 0) { double to = f->seek; f->seek = -1; f->pics.clear(); f->snd.clear(); f->end = false; turn = f->turn; l.unlock(); PROPVARIANT v; PropVariantInit(&v); v.vt = VT_I8; v.hVal.QuadPart = (LONGLONG)(to * 1e7); f->rd->SetCurrentPosition(GUID_NULL, v); continue; }
			if (f->end || (f->pics.size() >= 10 && (!f->sound || f->snd.size() > 48000)) || f->pics.size() > 60) { l.unlock(); Sleep(4); continue; } }
		DWORD si = 0, fl = 0; LONGLONG ts = 0; IMFSample* s = nullptr; HRESULT hr = f->rd->ReadSample((DWORD)MF_SOURCE_READER_ANY_STREAM, 0, &si, &fl, &ts, &s); if (FAILED(hr) || (fl & MF_SOURCE_READERF_ENDOFSTREAM)) { static thread_local int ends; if (FAILED(hr) || !f->sound || ++ends >= 2 || si == 0xFFFFFFFF) { ends = 0; f->end = true; } }
		if (!s) continue; IMFMediaType* t = nullptr; GUID mj = {}; if (SUCCEEDED(f->rd->GetCurrentMediaType(si, &t))) t->GetGUID(MF_MT_MAJOR_TYPE, &mj); drop(t); IMFMediaBuffer* b = nullptr; BYTE* p = nullptr; DWORD n = 0; if (SUCCEEDED(s->ConvertToContiguousBuffer(&b)) && SUCCEEDED(b->Lock(&p, nullptr, &n))) {
			if (mj == MFMediaType_Video) { long pitch = std::abs(f->stride); int o = (f->w * 3 + 3) & ~3; Pic q; q.t = ts / 1e7; q.d.resize((size_t)o * f->h); if (n >= (DWORD)pitch * f->h) for (int y = 0; y < f->h; y++) { const u8* r = p + (size_t)pitch * (f->stride < 0 ? y : f->h - 1 - y); u8* w = &q.d[(size_t)o * y]; for (int x = 0; x < f->w; x++, r += 4, w += 3) w[0] = r[0], w[1] = r[1], w[2] = r[2]; }   // lowest line first, three bytes a dot
				std::lock_guard l(f->m); if (f->seek < 0) f->pics.push_back(std::move(q)); }
			else { std::lock_guard l(f->m); if (f->seek < 0) f->snd.insert(f->snd.end(), (float*)p, (float*)p + n / 4); }
			b->Unlock(); } drop(b); drop(s); }
	CoUninitialize(); }
void filmMix(float* o, int n) { std::lock_guard g(s_fm); for (auto& [id, f] : s_f) { if (!f->run || !f->primed || !f->sound) continue; std::lock_guard l(f->m); float v = f->vol <= -10000 ? 0.f : std::pow(10.f, f->vol / 2000.f); size_t k = std::min<size_t>(f->snd.size(), 2 * n); for (size_t i = 0; i < k; i++) o[i] += f->snd[i] * v; f->snd.erase(f->snd.begin(), f->snd.begin() + k); } }
// ---- the game's renderer: its functions get what DirectShow would hand them ----
static u32 thisCall(u32 self, u32 fn, u32 arg) { u32 keep = g_ecx; g_ecx = self; u32 r = call(fn, { arg }); g_ecx = keep; return r; }
static u32 connect(Film& f) { if (!f.filter) return 0; int o = (f.w * 3 + 3) & ~3; f.mem = galloc(o * f.h + 64); memset(P(f.mem), 0, o * f.h); u32 m = f.mt = galloc(512), v = m + 128; memset(P(m), 0, 512); static const u32 g[] = { 0x73646976, 0x00100000, 0xAA000080, 0x719B3800, 0xE436EB7D, 0x11CE524F, 0x2000539F, 0x70A70BAF }; memcpy(P(m), g, 32); M(m + 32) = 1; M(m + 40) = o * f.h; static const u32 vi[] = { 0x05589F80, 0x11CEC356, 0xAA0001BF, 0x5A595500 }; memcpy(P(m + 44), vi, 16); M(m + 64) = 88; M(m + 68) = v;
	M(v + 8) = f.w; M(v + 12) = f.h; M(v + 40) = 333667; M(v + 48) = 40; M(v + 52) = f.w; M(v + 56) = f.h; M<u16>(v + 60) = 1; M<u16>(v + 62) = 24; M(v + 68) = o * f.h; u32 self = f.filter - 12; u32 r = thisCall(self, 0xA3B590, m); if (r) { say("film: the renderer refuses the picture (%X)", r); return r; } r = thisCall(self, 0xA3B5F0, m); if (r) say("film: no texture (%X)", r); return r; }
static u32 s_vt[7];
static u32 face(Film& f, int k) { u32 o = galloc(16); M(o) = s_vt[k]; M(o + 4) = f.id; return o; }
static std::shared_ptr<Film> of(u32* a) { std::lock_guard g(s_fm); auto i = s_f.find(M(a[0] + 4)); return i == s_f.end() ? nullptr : i->second; }
static u32 query(u32* a) { auto f = of(a); u32 k; switch (M(a[1])) { case 0x56A868B1: k = 1; break; case 0x56A868B6: case 0x56A868C0: k = 2; break; case 0x56A868B2: k = 3; break; case 0x36B73880: k = 4; break; case 0x56A868B3: k = 5; break; case 0: case 0x56A868A9: case 0x56A8689F: k = 0; break; default: say("film: interface %08X is missing", M(a[1])); M(a[2]) = 0; return 0x80004002; } if (!f) return 0x80004005; f->ref++; M(a[2]) = face(*f, k); return 0; }
static u32 addRef(u32* a) { auto f = of(a); return f ? ++f->ref : 1; }
bool filmOn() { std::lock_guard g(s_fm); return !s_f.empty(); }
static u32 release(u32* a) { auto f = of(a); if (!f || --f->ref > 0) return f ? f->ref : 0; say("film %s: closed at %.1f s, %d pictures, %d skipped", f->name.c_str(), f->t(), f->shown, f->late); { std::lock_guard g(s_fm); s_f.erase(f->id); } return 0; }
static u32 load(Film& f, u32 name) { std::wstring w = P<wchar_t>(name); std::string s(w.begin(), w.end()); f.name = s.substr(s.find_last_of("\\/") + 1); static const bool none = getenv("NOFILMS") != nullptr; if (none) { f.empty = f.end = true; f.w = f.h = 16; return 0; }
	std::string m = s.substr(0, s.rfind('.')) + ".mp4"; std::wstring h = hostPath(m.c_str()); if (GetFileAttributesW(h.c_str()) == INVALID_FILE_ATTRIBUTES) h = hostPath(s.c_str()); wchar_t full[1024]; if (GetFullPathNameW(h.c_str(), 1024, full, nullptr)) h = full; if (!open(f, h)) return 0x80040265; f.th = std::thread(work, &f); return 0; }
static const Import graph[] = { { "QueryInterface", 3, query }, { "AddRef", 1, addRef }, { "Release", 1, release }, { "AddFilter", 3, FN { auto f = of(a); if (f) f->filter = a[1]; return 0; } }, { "RemoveFilter", 2, FN { auto f = of(a); if (f && f->filter == a[1]) f->filter = 0; return 0; } }, { "EnumFilters", 2, FN { return 0x80004001; } }, { "FindFilterByName", 3, FN { return 0x80004005; } }, { "ConnectDirect", 4, zero }, { "Reconnect", 2, zero }, { "Disconnect", 2, zero }, { "SetDefaultSyncSource", 1, zero },
	{ "Connect", 3, FN { auto f = of(a); return f ? connect(*f) : 0x80004005; } }, { "Render", 2, FN { auto f = of(a); return f ? connect(*f) : 0x80004005; } }, { "RenderFile", 3, FN { auto f = of(a); if (!f) return 0x80004005; u32 r = load(*f, a[1]); return r ? r : connect(*f); } }, { "AddSourceFilter", 4, FN { auto f = of(a); if (!f) return 0x80004005; f->sound = false; u32 r = load(*f, a[1]); if (r) return r; f->ref++; M(a[3]) = face(*f, 6); return 0; } }, { "SetLogFile", 2, zero }, { "Abort", 1, zero }, { "ShouldOperationContinue", 1, zero } };
static const Import source[] = { { "QueryInterface", 3, query }, { "AddRef", 1, addRef }, { "Release", 1, release }, { "GetClassID", 2, zero }, { "Stop", 1, zero }, { "Pause", 1, zero }, { "Run", 3, zero }, { "GetState", 3, zero }, { "SetSyncSource", 2, zero }, { "GetSyncSource", 2, zero }, { "EnumPins", 2, FN { return 0x80004001; } }, { "FindPin", 3, FN { auto f = of(a); f->ref++; M(a[2]) = face(*f, 6); return 0; } }, { "QueryFilterInfo", 2, FN { return 0x80004001; } }, { "JoinFilterGraph", 3, zero }, { "QueryVendorInfo", 2, FN { return 0x80004001; } } };
#define DISP { "QueryInterface", 3, query }, { "AddRef", 1, addRef }, { "Release", 1, release }, { "GetTypeInfoCount", 2, zero }, { "GetTypeInfo", 4, FN { return 0x80004001; } }, { "GetIDsOfNames", 6, FN { return 0x80004001; } }, { "Invoke", 9, FN { return 0x80004001; } }
static void halt(Film& f) { f.pos = f.t(); f.run = false; }
static void go(Film& f, double t) { std::lock_guard l(f.m); f.pos = t; f.primed = false; f.told = false; if (f.empty) return; f.seek = t; f.pics.clear(); f.snd.clear(); f.end = false; }
static const Import control[] = { DISP, { "Run", 1, FN { auto f = of(a); if (f && !f->run) { f->run = true; f->base = clockUs() / 1e6 - f->pos; } return 0; } }, { "Pause", 1, FN { auto f = of(a); if (f) halt(*f); return 0; } }, { "Stop", 1, FN { auto f = of(a); if (f) halt(*f); return 0; } }, { "GetState", 3, FN { auto f = of(a); if (a[2]) M(a[2]) = f && f->run ? 2 : 0; return 0; } }, { "RenderFile", 2, FN { return 0x80004001; } }, { "AddSourceFilter", 3, FN { return 0x80004001; } }, { "get_FilterCollection", 2, FN { return 0x80004001; } }, { "get_RegFilterCollection", 2, FN { return 0x80004001; } }, { "StopWhenReady", 1, FN { auto f = of(a); if (f) halt(*f); return 0; } } };
// the game asks for events once a picture: the moment to show the next one
static bool pump(Film& f) { if (!f.run) return false; if (f.empty) return !std::exchange(f.told, true); Pic p; bool have = false; { std::lock_guard l(f.m); if (!f.primed) { if (f.seek >= 0 || (f.pics.empty() && !f.end) || (f.sound && f.snd.size() < 9600 && !f.end && f.pics.size() < 10)) return false; f.primed = true; f.base = clockUs() / 1e6 - f.pos; } double t = f.t(); while (!f.pics.empty() && f.pics.front().t <= t + .004) { if (have) f.late++; p = std::move(f.pics.front()); f.pics.pop_front(); have = true; } }
	if (have && f.filter) { f.shown++; f.last = p.t; memcpy(P(f.mem), p.d.data(), p.d.size()); static u32 vt; if (!vt) { static const Import smp[] = { { "QueryInterface", 3, FN { return 0x80004002; } }, { "AddRef", 1, one }, { "Release", 1, one }, { "GetPointer", 2, FN { M(a[1]) = M(a[0] + 4); return 0; } }, { "GetSize", 1, FN { return M(a[0] + 8); } } }; vt = makeVtable("FilmSample", smp, 5); } if (!f.sample) f.sample = galloc(16); M(f.sample) = vt; M(f.sample + 4) = f.mem; M(f.sample + 8) = (u32)p.d.size(); thisCall(f.filter - 12, 0xA3B730, f.sample); }
	bool done; { std::lock_guard l(f.m); done = f.end && f.pics.empty() && (f.snd.size() < 2000 || f.t() > f.len + .5); } return done && !std::exchange(f.told, true); }
static const Import event[] = { DISP, { "GetEventHandle", 2, FN { return 0x80004001; } }, { "GetEvent", 5, FN { auto f = of(a); if (f && pump(*f)) { M(a[1]) = 1; M(a[2]) = M(a[3]) = 0; return 0; } return 0x80004004; } }, { "WaitForCompletion", 3, FN { auto f = of(a); if (f) pump(*f); return 0x80004004; } }, { "CancelDefaultHandling", 2, zero }, { "RestoreDefaultHandling", 2, zero }, { "FreeEventParams", 4, zero } };
static double num(u32* a) { double d; memcpy(&d, a, 8); return d; } static void put(u32 at, double d) { memcpy(P(at), &d, 8); } static void put64(u32 at, double s) { long long v = (long long)(s * 1e7); if (at) memcpy(P(at), &v, 8); }
static const Import position[] = { DISP, { "get_Duration", 2, FN { put(a[1], of(a)->len); return 0; } }, { "put_CurrentPosition", 3, FN { auto f = of(a); if (f) go(*f, num(a + 1)); return 0; } }, { "get_CurrentPosition", 2, FN { put(a[1], of(a)->t()); return 0; } }, { "get_StopTime", 2, FN { put(a[1], of(a)->len); return 0; } }, { "put_StopTime", 3, zero }, { "get_PrerollTime", 2, FN { put(a[1], 0); return 0; } }, { "put_PrerollTime", 3, zero }, { "put_Rate", 3, zero }, { "get_Rate", 2, FN { put(a[1], 1); return 0; } }, { "CanSeekForward", 2, FN { M(a[1]) = 0xFFFFFFFF; return 0; } }, { "CanSeekBackward", 2, FN { M(a[1]) = 0xFFFFFFFF; return 0; } } };
static const Import seeking[] = { { "QueryInterface", 3, query }, { "AddRef", 1, addRef }, { "Release", 1, release }, { "GetCapabilities", 2, FN { M(a[1]) = 0x3F; return 0; } }, { "CheckCapabilities", 2, zero }, { "IsFormatSupported", 2, zero }, { "QueryPreferredFormat", 2, zero }, { "GetTimeFormat", 2, zero }, { "IsUsingTimeFormat", 2, zero }, { "SetTimeFormat", 2, zero }, { "GetDuration", 2, FN { put64(a[1], of(a)->len); return 0; } }, { "GetStopPosition", 2, FN { put64(a[1], of(a)->len); return 0; } }, { "GetCurrentPosition", 2, FN { put64(a[1], of(a)->t()); return 0; } }, { "ConvertTimeFormat", 6, FN { return 0x80004001; } },
	{ "SetPositions", 5, FN { auto f = of(a); if (f && a[1] && (a[2] & 3) == 1) { long long v; memcpy(&v, P(a[1]), 8); go(*f, v / 1e7); } return 0; } }, { "GetPositions", 3, FN { put64(a[1], of(a)->t()); put64(a[2], of(a)->len); return 0; } }, { "GetAvailable", 3, FN { put64(a[1], 0); put64(a[2], of(a)->len); return 0; } }, { "SetRate", 3, zero }, { "GetRate", 2, FN { put(a[1], 1); return 0; } }, { "GetPreroll", 2, FN { put64(a[1], 0); return 0; } } };
static const Import audio[] = { DISP, { "put_Volume", 2, FN { auto f = of(a); if (f) f->vol = (int)a[1]; return 0; } }, { "get_Volume", 2, FN { M(a[1]) = of(a)->vol; return 0; } }, { "put_Balance", 2, zero }, { "get_Balance", 2, FN { M(a[1]) = 0; return 0; } } };
u32 newFilm(u32 out) { if (!s_vt[0]) { s_vt[0] = makeVtable("FilmGraph", graph, 18); s_vt[1] = makeVtable("FilmControl", control, 16); s_vt[2] = makeVtable("FilmEvent", event, 13); s_vt[3] = makeVtable("FilmPosition", position, 18); s_vt[4] = makeVtable("FilmSeeking", seeking, 20); s_vt[5] = makeVtable("FilmAudio", audio, 11); s_vt[6] = makeVtable("FilmSource", source, 15); }
	auto f = std::make_shared<Film>(); f->id = ++s_id; { std::lock_guard g(s_fm); s_f[f->id] = f; } M(out) = face(*f, 0); return 0; }
