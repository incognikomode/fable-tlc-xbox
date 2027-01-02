// fable.cpp: Fable: the Windows functions that only this game asks for
#include "pad.h"
void actStats();
#include <vector>
#include <map>
#define FN [](u32* a) -> u32
#include "ini.inc"
static u32 one(u32*) { return 1; } static u32 zero(u32*) { return 0; } void postMsg(u32, u32, u32); u32 newSound(u32 out);
// ReadFileEx: the routine for "finished" runs when the thread that asked waits alertably, never inside the call itself
struct Later { u32 fn, err, n, o; }; static std::map<u32, std::vector<Later>> s_later;
static void later(u32 fn, u32 err, u32 n, u32 o) { if (fn) s_later[g_me->id].push_back({ fn, err, n, o }); }
static bool runLater() { auto i = s_later.find(g_me->id); if (i == s_later.end() || i->second.empty()) return false; std::vector<Later> v; v.swap(i->second); for (auto& l : v) call(l.fn, { l.err, l.n, l.o }); return true; }
// threads take turns here: one that waits by asking the time over and over hands over its turn every 2 ms
static void busy() { static u64 last; static u32 who; u64 n = clockMs(); if (who != g_me->id) { who = g_me->id; last = n; } else if (n - last >= 2) { last = n; yieldTurn(); } }
static u32 busyTick(u32*) { busy(); return (u32)clockMs(); }
static u32 leave7(u32* a) { u32 c = a[0]; if (M(c + 8) && !--M(c + 8)) { M(c + 12) = 0; busy(); } return 0; }   // also when a lock is released: the other thread may be waiting for exactly that one
static const Import tick7[] = { { "GetTickCount", 0, busyTick }, { "LeaveCriticalSection", 1, leave7 } };
static u32 mode(u32* a) { static const int M_[][2] = { { 960, 540 }, { 1280, 720 }, { 1920, 1080 } }; u32 i = a[1], d = a[2]; if ((int)i >= 3) return 0; memset(P(d), 0, 148); M<u16>(d + 36) = 148; M(d + 40) = 0x5C0000; bool now = (int)i < 0; M(d + 104) = 32; M(d + 108) = now ? g_w : M_[i][0]; M(d + 112) = now ? g_h : M_[i][1]; M(d + 120) = 60; return 1; }
static void keyName(u32 k, char* b) {   // names of the US keyboard, for the key list in the options
	static const char* const N[] = { "", "Esc", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=", "Backspace", "Tab", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "[", "]", "Enter", "Ctrl", "A", "S", "D", "F", "G", "H", "J", "K", "L", ";", "'", "`", "Shift", "\\", "Z", "X", "C", "V", "B", "N", "M", ",", ".", "/", "Right Shift", "Num *", "Alt", "Space", "Caps Lock", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "Pause", "Scroll Lock", "Num 7", "Num 8", "Num 9", "Num -", "Num 4", "Num 5", "Num 6", "Num +", "Num 1", "Num 2", "Num 3", "Num 0", "Num Del", "", "", "", "F11", "F12" };
	static const std::map<u32, const char*> X = { { 0x11C, "Num Enter" }, { 0x11D, "Right Ctrl" }, { 0x135, "Num /" }, { 0x138, "Right Alt" }, { 0x145, "Num Lock" }, { 0x147, "Home" }, { 0x148, "Up" }, { 0x149, "Page Up" }, { 0x14B, "Left" }, { 0x14D, "Right" }, { 0x14F, "End" }, { 0x150, "Down" }, { 0x151, "Page Down" }, { 0x152, "Insert" }, { 0x153, "Delete" } };
	auto i = X.find(k); strcpy(b, i != X.end() ? i->second : k < sizeof N / sizeof *N ? N[k] : ""); }
static const Import user[] = {
	{ "ChangeDisplaySettingsA", 2, FN { if (a[0]) say("display mode %ux%u, %u bits", M(a[0] + 108), M(a[0] + 112), M(a[0] + 104)); return 0; } }, { "EnumDisplaySettingsA", 3, mode }, { "FindWindowA", 2, zero }, { "GetClassInfoExA", 3, [](u32* a) -> u32 { static u32 p = method("default window", 4, zero); memset(P(a[2] + 4), 0, 44); M(a[2] + 8) = p; return 1; } }, { "GetParent", 1, zero }, { "GetSystemMetrics", 1, FN { return a[0] == 0 ? g_w : a[0] == 1 ? g_h : a[0] == 43 ? 3 : a[0] == 19 || a[0] == 75 ? 1 : 0; } },
	{ "GetKeyNameTextA", 3, FN { char b[64] = ""; keyName(a[0] >> 16 & 0x1FF, b); u32 n = (u32)strlen(b); if (a[2] && n >= a[2]) b[n = a[2] - 1] = 0; strcpy(P<char>(a[1]), b); return n; } }, { "GetUpdateRect", 3, zero }, { "GetWindowDC", 1, FN { return 0x700; } }, { "MoveWindow", 6, one }, { "RegisterWindowMessageA", 1, FN { return 0xC123; } }, { "SetCapture", 1, zero }, { "ReleaseCapture", 0, one }, { "UnregisterClassA", 2, one }, { "WaitMessage", 0, FN { Sleep(1); return 1; } },
	{ "ToAscii", 5, FN { u32 k = a[0]; bool sh = M<u8>(a[2] + 16) & 0x80; u32 c = k >= 'A' && k <= 'Z' ? (sh ? k : k + 32) : k >= '0' && k <= '9' || k == ' ' || k == 13 || k == 8 || k == 27 ? k : k == 0xBE ? '.' : k == 0xBD ? '-' : 0; M<u16>(a[3]) = (u16)c; return c != 0; } },
};
static std::map<u32, std::string> s_atoms;
static const Import kernel[] = {
	{ "GlobalAddAtomA", 1, FN { u32 n = 0xC000 + (u32)s_atoms.size(); s_atoms[n] = S(a[0]); return n; } }, { "GlobalDeleteAtom", 1, zero }, { "GlobalGetAtomNameA", 3, FN { auto i = s_atoms.find(a[0]); if (i == s_atoms.end()) return 0; strncpy(P<char>(a[1]), i->second.c_str(), a[2]); return (u32)i->second.size(); } },
	{ "GetSystemTime", 1, FN { GetSystemTime(P<SYSTEMTIME>(a[0])); return 0; } }, { "FileTimeToDosDateTime", 3, FN { return FileTimeToDosDateTime(P<FILETIME>(a[0]), P<WORD>(a[1]), P<WORD>(a[2])); } },
};
static const Import dsound[] = { { "#1", 3, FN { return newSound(a[1]); } }, { "#2", 2, FN { static u32 n; if (!n) { n = galloc(32); strcpy(P<char>(n), "Speakers"); } call(a[0], { 0, n, n + 9, a[1] }); return 0; } } };
static const Import eax[] = { { "#5", 3, FN { say("sound through EAX"); return newSound(a[1]); } } };
static const Import winmm[] = { { "midiInOpen", 5, FN { return 2; } }, { "midiInStart", 1, zero }, { "midiInPrepareHeader", 3, zero }, { "midiInUnprepareHeader", 3, zero }, { "midiInAddBuffer", 3, zero } };
static const Import kernel2[] = {
	{ "DebugBreak", 0, zero }, { "GetPrivateProfileStringA", 6, iniGet }, { "WritePrivateProfileStringA", 4, iniSet }, { "OpenFile", 3, FN { return 0xFFFFFFFF; } }, { "PulseEvent", 1, one }, { "SetPriorityClass", 2, one }, { "WaitForSingleObjectEx", 3, FN { if (a[2] && runLater()) return 192; return call(findImport("kernel32.dll", "WaitForSingleObject"), { a[0], a[1] }); } } };
static const Import user3[] = { { "CallWindowProcA", 5, FN { return call(a[0], { a[1], a[2], a[3], a[4] }); } }, { "IsIconic", 1, zero }, { "wvsprintfA", 3, FN { extern std::string formatArgs(const char*, u32); std::string s = formatArgs(S(a[1]), a[2]); strcpy(P<char>(a[0]), s.c_str()); return (u32)s.size(); } } };
static u32 off(u32*) { return 0xFFFFFFFF; } static u32 swap2(u32* a) { return (a[0] & 255) << 8 | (a[0] >> 8 & 255); } static u32 swap4(u32* a) { return _byteswap_ulong(a[0]); }
// no network: the single player game talks to its own server inside the program
static const Import sock[] = { { "#1", 3, off }, { "#2", 3, off }, { "#3", 1, off }, { "#4", 3, off }, { "#5", 3, off }, { "#6", 3, off }, { "#7", 5, off }, { "#8", 1, swap4 }, { "#9", 1, swap2 }, { "#10", 1, off }, { "#11", 1, zero }, { "#12", 3, off }, { "#13", 2, off }, { "#14", 1, swap4 }, { "#15", 1, swap2 }, { "#16", 4, off }, { "#17", 6, off }, { "#18", 5, zero }, { "#19", 4, off }, { "#20", 6, off }, { "#21", 5, off }, { "#22", 2, off }, { "#23", 3, off }, { "#51", 3, zero }, { "#52", 1, zero }, { "#57", 2, off }, { "#111", 0, FN { return 10050; } }, { "#112", 1, zero }, { "#115", 2, FN { return 10091; } }, { "#116", 0, zero }, { "#151", 2, zero } };
static const Import di3[] = { { "DirectInputCreateA", 4, FN { u32 t[5] = { a[0], a[1], 0, a[2], a[3] }; extern u32 makeInput(u32*); return makeInput(t); } } };

// asked for by the engine's window code; there is one window and it is always ours
static u32 s_capture;
static const Import user4[] = {
	{ "GetMessageTime", 0, FN { return (u32)clockMs(); } }, { "RegisterHotKey", 4, one }, { "UnregisterHotKey", 2, one }, { "CloseWindow", 1, one }, { "SetKeyboardState", 1, one }, { "GetWindowThreadProcessId", 2, FN { if (a[1]) M(a[1]) = 4242; return 4243; } }, { "AttachThreadInput", 3, one }, { "GetMenuState", 3, zero }, { "IsWindow", 1, FN { return a[0] != 0; } },
	{ "MessageBeep", 1, one }, { "BringWindowToTop", 1, one }, { "BeginDeferWindowPos", 1, one }, { "EndDeferWindowPos", 1, one }, { "GetCapture", 0, FN { return s_capture; } }, { "WindowFromPoint", 2, FN { return call(findImport("user32.dll", "GetActiveWindow"), {}); } }, { "EnumChildWindows", 3, one }, { "GetSysColorBrush", 1, FN { return 0x710; } },
	{ "TrackPopupMenu", 7, zero }, { "GetSubMenu", 2, zero }, { "IsZoomed", 1, zero }, { "InsertMenuItemA", 4, zero }, { "CreatePopupMenu", 0, FN { return 0x720; } }, { "SetParent", 2, zero }, { "ValidateRect", 2, one }, { "EmptyClipboard", 0, one }, { "SetClipboardData", 2, zero }, { "GetWindowTextLengthA", 1, zero },
	{ "CreateDialogIndirectParamA", 5, zero }, { "CreateDialogParamA", 5, zero },
};
static const Import kernel3[] = { { "GetComputerNameA", 2, FN { strcpy(P<char>(a[0]), "XBOX"); M(a[1]) = 4; return 1; } }, { "GetVolumeInformationA", 8, FN { if (a[1]) M<u8>(a[1]) = 0; if (a[3]) M(a[3]) = 0x12345678; if (a[4]) M(a[4]) = 255; if (a[5]) M(a[5]) = 0; if (a[6]) strcpy(P<char>(a[6]), "NTFS"); return 1; } }, { "GetProcessWorkingSetSize", 3, FN { M(a[1]) = 256 << 20; M(a[2]) = 512 << 20; return 1; } } };
static const Import winmm2[] = { { "timeBeginPeriod", 1, zero }, { "timeEndPeriod", 1, zero } };
static const Import comctl[] = { { "#17", 0, zero } }; static const Import shell[] = { { "ShellExecuteA", 6, FN { say("the game wanted to open %s", a[2] ? S(a[2]) : "?"); return 33; } } }; static const Import olecom[] = { { "CoCreateGuid", 1, FN { static u32 n = 1; for (int i = 0; i < 4; i++) M(a[0] + 4 * i) = 0x52565301 * (n + i); n++; return 0; } } };
// the wide-character twins hand on to the plain ones
static u32 plain(u32 w) { if (w < 0x10000) return w; std::string t; for (; M<u16>(w); w += 2) t += (char)M<u16>(w); u32 a = galloc((u32)t.size() + 1); strcpy(P<char>(a), t.c_str()); return a; }
template <int N, int T> static u32 wide(u32* a) { static const char* const F[] = { "GetModuleHandleA", "RegisterWindowMessageA", "LoadCursorA", "LoadIconA", "GetWindowLongA", "SetWindowLongA", "DefWindowProcA", "PostMessageA", "DispatchMessageA", "PeekMessageA" }; u32 b[8]; for (int i = 0; i < 8; i++) b[i] = a[i]; if (T >= 0) b[T] = plain(b[T]); u32 f = findImport(N ? "user32.dll" : "kernel32.dll", F[N]);
	switch (N) { case 0: case 1: case 8: return call(f, { b[0] }); case 2: case 3: case 4: return call(f, { b[0], b[1] }); case 5: return call(f, { b[0], b[1], b[2] }); case 9: return call(f, { b[0], b[1], b[2], b[3], b[4] }); } return call(f, { b[0], b[1], b[2], b[3] }); }
static const Import wideK[] = { { "GlobalAddAtomW", 1, [](u32* a) -> u32 { return call(findImport("kernel32.dll", "GlobalAddAtomA"), { plain(a[0]) }); } }, { "GetModuleHandleW", 1, wide<0, 0> } };
static const Import wideU[] = { { "RegisterWindowMessageW", 1, wide<1, 0> }, { "LoadCursorW", 2, wide<2, 1> }, { "LoadIconW", 2, wide<3, 1> }, { "GetWindowLongW", 2, wide<4, -1> }, { "SetWindowLongW", 3, wide<5, -1> }, { "DefWindowProcW", 4, wide<6, -1> }, { "PostMessageW", 4, wide<7, -1> }, { "DispatchMessageW", 1, wide<8, -1> }, { "PeekMessageW", 5, wide<9, -1> } };
struct Beat { u32 cb, user, ms; bool once; double at; }; static std::map<u32, Beat> s_beats; static std::atomic<bool> s_newBeat{ false };   // one thread serves all timers, as Windows does; the sound engine asks for a new single beat 100 times a second
static u32 beatThread(u32*) { for (;;) { double n = now(), next = n + 1; u32 due = 0; for (auto& [id, b] : s_beats) if (b.at <= n) { if (!due || b.at < s_beats[due].at) due = id; } else next = std::min(next, b.at);
	if (!due) { s_newBeat = false; block([] { return s_newBeat.load(); }, std::max(1u, (u32)((next - n) * 1000 + .5))); continue; }
	Beat b = s_beats[due]; if (b.once) s_beats.erase(due); else { Beat& q = s_beats[due]; q.at += b.ms / 1000.; if (q.at < n - .1) q.at = n; } call(b.cb, { due, 0, b.user, 0, 0 }); } }
static const Import winmm3[] = { { "timeSetEvent", 5, FN { static u32 n = 16, th; if (!th) th = method("timer", 1, beatThread); u32 id = ++n; s_beats[id] = { a[2], a[3], std::max(1u, a[0]), !(a[4] & 1), now() + std::max(1u, a[0]) / 1000. }; s_newBeat = true; if (id < 20) say("a timer every %u ms: %X", a[0], a[2]); static bool on; if (!on) { on = true; newTask(th, 0, 0x40000, false); } return id; } }, { "timeKillEvent", 1, FN { s_beats.erase(a[0]); return 0; } }, { "waveOutGetDevCapsA", 3, FN { return 2; } }, { "waveOutOpen", 6, FN { return 2; } } };
static const Import user5[] = { { "DrawTextExA", 6, zero }, { "DefMDIChildProcA", 4, zero }, { "GetWindowTextA", 3, FN { if (a[2]) M<u8>(a[1]) = 0; return 0; } }, { "GetWindow", 2, zero }, { "GetDlgCtrlID", 1, zero }, { "GetSysColor", 1, FN { return 0xC0C0C0; } }, { "DrawFocusRect", 2, one }, { "DrawEdge", 4, one }, { "IsWindowEnabled", 1, one }, { "SetMenuItemInfoA", 4, one }, { "GetMenuItemInfoA", 4, zero }, { "GetMenuItemCount", 1, zero }, { "PostThreadMessageA", 4, FN { bool toThread(u32, u32, u32, u32); return toThread(a[0], a[1], a[2], a[3]); } }, { "IsWindowVisible", 1, one }, { "GetTopWindow", 1, zero } };
static const Import gdi2[] = { { "CreateDIBitmap", 6, FN { return 0x730; } }, { "PatBlt", 6, one }, { "LineTo", 3, one }, { "MoveToEx", 4, one }, { "CreatePen", 3, FN { return 0x731; } }, { "ExtTextOutA", 8, one }, { "SetPixel", 4, zero }, { "SetStretchBltMode", 2, one }, { "GetPixel", 3, zero } };
static const Import kernel4[] = { { "OpenEventA", 3, zero }, { "GetThreadLocale", 0, FN { return 0x409; } } }; static const Import shell2[] = { { "Shell_NotifyIconA", 2, one } }; static const Import comdlg[] = { { "ChooseColorA", 1, zero } }; static const Import iphlp[] = { { "GetAdaptersInfo", 2, FN { return 232; } } };
static u32 bstr(const wchar_t* w, u32 n) { u32 b = galloc(4 + 2 * n + 2); M(b) = 2 * n; for (u32 i = 0; i < n; i++) M<u16>(b + 4 + 2 * i) = w ? w[i] : 0; M<u16>(b + 4 + 2 * n) = 0; return b + 4; }
static const Import ole4[] = { { "#2", 1, FN { return a[0] ? bstr(P<wchar_t>(a[0]), (u32)wcslen(P<wchar_t>(a[0]))) : 0; } }, { "#4", 2, FN { return bstr(a[0] ? P<wchar_t>(a[0]) : nullptr, a[1]); } }, { "#6", 1, FN { if (a[0]) gfree(a[0] - 4); return 0; } }, { "#7", 1, FN { return a[0] ? M(a[0] - 4) / 2 : 0; } }, { "#35", 3, FN { return 0x800401E3; } }, { "#411", 3, zero }, { "#23", 2, FN { return 0x80070057; } }, { "#24", 1, zero }, { "#8", 1, FN { M(a[0]) = 0; return 0; } }, { "#9", 1, FN { if (M<u16>(a[0]) == 8 && M(a[0] + 8)) gfree(M(a[0] + 8) - 4); M(a[0]) = 0; return 0; } } };
static const Import ds8[] = { { "#11", 3, FN { return newSound(a[1]); } } }; static const Import eax8[] = { { "#6", 3, FN { return newSound(a[1]); } } };
static const Import sock2[] = { { "#1", 3, off }, { "#2", 3, off }, { "#3", 1, off }, { "#4", 3, off }, { "#5", 3, off }, { "#6", 3, off }, { "#7", 5, off }, { "#8", 1, swap4 }, { "#9", 1, swap2 }, { "#10", 3, off }, { "#11", 1, zero }, { "#12", 1, zero }, { "#13", 2, off }, { "#14", 1, swap4 }, { "#15", 1, swap2 }, { "#16", 4, off }, { "#17", 6, off }, { "#18", 5, zero }, { "#19", 4, off }, { "#20", 6, off }, { "#21", 5, off }, { "#22", 2, off }, { "#23", 3, off }, { "#52", 1, zero }, { "#111", 0, FN { return 10050; } }, { "#115", 2, FN { return 10091; } }, { "#116", 0, zero }, { "#151", 2, zero }, { "WSAIoctl", 9, off }, { "WSASocketW", 6, off } };
void errorText() { }
#include "post.inc"

// ==== Uru ====
void setErr(u32); u32 closeAny(u32);
// ---- the sound file reader of Windows (mmio): RIFF files in pieces, over the game's own files
struct Mm { u32 h, buf, base = 0, fill = 0, at = 0; bool write = false, dirty = false; }; static std::map<u32, Mm> s_mm;   // base: where the buffer stands in the file, fill: bytes in it, at: position in the buffer
static const u32 MB = 8192; static u32 kf(const char* n, std::initializer_list<u32> a) { return call(findImport("kernel32.dll", n), a); }
static void mmFlush(Mm& m) { if (!m.dirty) return; u32 t = galloc(16); kf("SetFilePointer", { m.h, m.base, 0, 0 }); kf("WriteFile", { m.h, m.buf, m.fill, t, 0 }); gfree(t); m.dirty = false; }
static void mmFill(Mm& m, u32 pos) { mmFlush(m); u32 t = galloc(16); M(t) = 0; m.base = pos; m.at = 0; kf("SetFilePointer", { m.h, pos, 0, 0 }); kf("ReadFile", { m.h, m.buf, MB, t, 0 }); m.fill = M(t); gfree(t); }
static u32 mmSize(Mm& m) { return std::max((u32)kf("GetFileSize", { m.h, 0 }), m.base + m.fill); }
static void mmSeek(Mm& m, u32 pos) { if (pos >= m.base && pos <= m.base + m.fill && (m.write || pos < m.base + m.fill)) m.at = pos - m.base; else if (m.write) { mmFill(m, pos); } else mmFill(m, pos); }
static u32 mmRead(Mm& m, void* to, u32 n) { u32 g = 0; while (g < n) { if (m.at >= m.fill) { mmFill(m, m.base + m.at); if (!m.fill) break; } u32 k = std::min(n - g, m.fill - m.at); if (to) memcpy((u8*)to + g, P<u8>(m.buf) + m.at, k); m.at += k; g += k; } return g; }
static u32 mmWrite(Mm& m, const void* from, u32 n) { u32 g = 0; while (g < n) { if (m.at >= MB) mmFill(m, m.base + m.at); u32 k = std::min(n - g, MB - m.at); memcpy(P<u8>(m.buf) + m.at, (const u8*)from + g, k); m.at += k; m.fill = std::max(m.fill, m.at); m.dirty = true; g += k; } return g; }
static u32 mmTell(Mm& m) { return m.base + m.at; } static Mm* mmOf(u32 h) { auto i = s_mm.find(h); return i == s_mm.end() ? nullptr : &i->second; }
static void mmInfo(Mm& m, u32 h, u32 i) { M(i) = m.write ? 2 : 0; M(i + 4) = 0x20534F44; M(i + 20) = MB; M(i + 24) = m.buf; M(i + 28) = m.buf + m.at; M(i + 32) = m.buf + (m.write ? m.at : m.fill); M(i + 36) = m.buf + (m.write ? MB : 0); M(i + 40) = m.base; M(i + 44) = m.base + m.fill; M(i + 68) = h; }
static const Import mmio[] = {
	{ "mmioOpenA", 3, FN { u32 fl = a[2]; bool w = fl & 3, make = fl & 0x1000; if (!a[0]) return 0; u32 h = kf("CreateFileA", { a[0], w ? 0xC0000000 : 0x80000000, 1, 0, make ? 2u : 3u, 0, 0 }); if (h == 0xFFFFFFFF) { if (a[1]) M(a[1] + 12) = 257; return 0; } static u32 n = 0x5000; Mm m; m.h = h; m.buf = galloc(MB); m.write = w; s_mm[++n] = m; if (a[1]) M(a[1] + 12) = 0; return n; } },
	{ "mmioClose", 2, FN { Mm* m = mmOf(a[0]); if (!m) return 5; mmFlush(*m); kf("CloseHandle", { m->h }); gfree(m->buf); s_mm.erase(a[0]); return 0; } },
	{ "mmioRead", 3, FN { Mm* m = mmOf(a[0]); return m ? mmRead(*m, P(a[1]), a[2]) : 0xFFFFFFFF; } }, { "mmioWrite", 3, FN { Mm* m = mmOf(a[0]); return m ? mmWrite(*m, P(a[1]), a[2]) : 0xFFFFFFFF; } },
	{ "mmioSeek", 3, FN { Mm* m = mmOf(a[0]); if (!m) return 0xFFFFFFFF; u32 p = a[2] == 0 ? a[1] : a[2] == 1 ? mmTell(*m) + a[1] : mmSize(*m) + a[1]; mmSeek(*m, p); return p; } },
	{ "mmioGetInfo", 3, FN { Mm* m = mmOf(a[0]); if (!m) return 5; memset(P(a[1]), 0, 72); mmInfo(*m, a[0], a[1]); return 0; } },
	{ "mmioSetInfo", 3, FN { Mm* m = mmOf(a[0]); if (!m) return 5; m->at = M(a[1] + 28) - m->buf; if (M(a[1]) & 0x10000000) { m->dirty = true; m->fill = std::max(m->fill, m->at); } return 0; } },
	{ "mmioAdvance", 3, FN { Mm* m = mmOf(a[0]); if (!m) return 5; if (a[1]) { m->at = M(a[1] + 28) - m->buf; if (M(a[1]) & 0x10000000) { m->dirty = true; m->fill = std::max(m->fill, m->at); } } mmFill(*m, m->base + m->at); if (a[1]) mmInfo(*m, a[0], a[1]); return 0; } },
	{ "mmioDescend", 4, FN { Mm* m = mmOf(a[0]); if (!m) return 5; u32 c = a[1], par = a[2], fl = a[3], want = M(c), type = M(c + 8), end = par ? M(par + 12) + M(par + 4) : 0xFFFFFFFF; if (fl & 0x20) { want = 0x46464952; } else if (fl & 0x40) want = 0x5453494C;
		for (;;) { u32 at = mmTell(*m), h[2]; if (at >= end || mmRead(*m, h, 8) != 8) return 265; u32 ty = 0; if (h[0] == 0x46464952 || h[0] == 0x5453494C) mmRead(*m, &ty, 4); if (!(fl & 0x70) || (h[0] == want && (fl & 0x10 || ty == type))) { M(c) = h[0]; M(c + 4) = h[1]; M(c + 8) = ty; M(c + 12) = at + 8; M(c + 16) = 0; return 0; } mmSeek(*m, at + 8 + h[1] + (h[1] & 1)); } } },
	{ "mmioAscend", 3, FN { Mm* m = mmOf(a[0]); if (!m) return 5; u32 c = a[1], end = M(c + 12) + M(c + 4); if (M(c + 16) & 0x10000000) { u32 n = mmTell(*m) - M(c + 12); if (n & 1) { u8 z = 0; mmWrite(*m, &z, 1); } if (n != M(c + 4)) { u32 now_ = mmTell(*m); mmSeek(*m, M(c + 12) - 4); mmWrite(*m, &n, 4); M(c + 4) = n; mmSeek(*m, now_); } return 0; } mmSeek(*m, end + (end & 1)); return 0; } },
	{ "mmioCreateChunk", 3, FN { Mm* m = mmOf(a[0]); if (!m) return 5; u32 c = a[1]; if (a[2] & 0x20) M(c) = 0x46464952; if (a[2] & 0x40) M(c) = 0x5453494C; u32 h[3] = { M(c), M(c + 4), M(c + 8) }; M(c + 12) = mmTell(*m) + 8; M(c + 16) = 0x10000000; mmWrite(*m, h, a[2] & 0x60 ? 12 : 8); return 0; } },
	{ "waveOutSetVolume", 2, zero }, { "waveOutRestart", 1, zero }, { "waveOutPause", 1, zero },
	{ "mixerGetNumDevs", 0, zero }, { "mixerOpen", 5, FN { return 2; } }, { "mixerClose", 1, zero }, { "mixerGetDevCapsA", 3, FN { return 2; } }, { "mixerGetLineInfoA", 3, FN { return 2; } }, { "mixerGetLineControlsA", 3, FN { return 2; } }, { "mixerGetControlDetailsA", 3, FN { return 2; } }, { "mixerSetControlDetails", 3, FN { return 2; } },
};
static u32 noAvi(u32*) { return 0x80044065; }
static const Import avi[] = { { "AVIStreamWrite", 8, noAvi }, { "AVIStreamGetFrameClose", 1, zero }, { "AVIMakeCompressedStream", 4, noAvi }, { "AVIStreamSetFormat", 4, noAvi }, { "AVISaveOptions", 5, zero }, { "AVIFileCreateStreamA", 3, noAvi }, { "AVIFileOpenA", 4, noAvi }, { "AVIFileRelease", 1, zero }, { "AVIStreamGetFrameOpen", 2, zero }, { "AVIStreamGetFrame", 2, zero } };
// no web: the online game closed years ago, nothing is sent anywhere
static const Import inet[] = { { "InternetOpenA", 5, zero }, { "InternetConnectA", 8, zero }, { "InternetCloseHandle", 1, one }, { "InternetReadFile", 4, zero }, { "InternetSetOptionA", 4, zero }, { "HttpOpenRequestA", 8, zero }, { "HttpQueryInfoA", 5, zero }, { "HttpAddRequestHeadersA", 4, zero }, { "HttpSendRequestA", 5, zero } };
static const Import reg[] = { { "RegOpenKeyExW", 5, FN { return 2; } }, { "RegQueryValueExW", 6, FN { return 2; } }, { "RegQueryInfoKeyA", 12, FN { return 2; } }, { "RegEnumKeyExA", 8, FN { return 259; } }, { "RegQueryValueA", 4, FN { return 2; } }, { "RegCreateKeyA", 3, FN { return call(findImport("advapi32.dll", "RegCreateKeyExA"), { a[0], a[1], 0, 0, 0, 0, 0, a[2], 0 }); } }, { "RegSetValueA", 5, zero } };
static std::string uuidText(u32 u) { char b[40]; const u8* p = P<u8>(u); snprintf(b, sizeof b, "%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x", M(u), M<u16>(u + 4), M<u16>(u + 6), p[8], p[9], p[10], p[11], p[12], p[13], p[14], p[15]); return b; }
static const Import rpc[] = { { "UuidCreateNil", 1, FN { memset(P(a[0]), 0, 16); return 0; } }, { "UuidIsNil", 2, FN { static const u8 z[16] = {}; if (a[1]) M(a[1]) = 0; return !memcmp(P(a[0]), z, 16); } },
	{ "UuidCompare", 3, FN { if (a[2]) M(a[2]) = 0; const u32 x = a[0], y = a[1]; if (M(x) != M(y)) return M(x) < M(y) ? ~0u : 1; for (int i = 4; i < 8; i += 2) if (M<u16>(x + i) != M<u16>(y + i)) return M<u16>(x + i) < M<u16>(y + i) ? ~0u : 1; int c = memcmp(P(x + 8), P(y + 8), 8); return c < 0 ? ~0u : c > 0; } },
	{ "UuidToStringA", 2, FN { u32 t = galloc(40); strcpy(P<char>(t), uuidText(a[0]).c_str()); M(a[1]) = t; return 0; } }, { "RpcStringFreeA", 1, FN { if (M(a[0])) gfree(M(a[0])); M(a[0]) = 0; return 0; } },
	{ "UuidFromStringA", 2, FN { unsigned v[11]; if (!a[0] || sscanf(S(a[0]), "%8x-%4x-%4x-%2x%2x-%2x%2x%2x%2x%2x%2x", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, v + 9, v + 10) != 11) return 1705; M(a[1]) = v[0]; M<u16>(a[1] + 4) = (u16)v[1]; M<u16>(a[1] + 6) = (u16)v[2]; for (int i = 0; i < 8; i++) M<u8>(a[1] + 8 + i) = (u8)v[3 + i]; return 0; } } };
static const Import kern5[] = { { "LoadLibraryExA", 3, FN { return call(findImport("kernel32.dll", "LoadLibraryA"), { a[0] }); } }, { "CreateNamedPipeA", 8, FN { return 0xFFFFFFFF; } }, { "ConnectNamedPipe", 2, zero }, { "DisconnectNamedPipe", 1, one }, { "GetOverlappedResult", 4, zero }, { "MulDiv", 3, FN { if (!a[2]) return 0xFFFFFFFF; long long p = (long long)(int)a[0] * (int)a[1], d = (int)a[2]; return (u32)((p + ((p < 0) == (d < 0) ? d / 2 : -d / 2)) / d); } }, { "lstrcmpiA", 2, FN { return (u32)_stricmp(S(a[0]), S(a[1])); } },
	{ "GetDiskFreeSpaceExA", 4, FN { for (int i = 1; i < 4; i++) if (a[i]) M<u64>(a[i]) = 3ull << 30; return 1; } }, { "GetProcessTimes", 5, FN { u64 t = (u64)(now() * 1e7); for (int i = 1; i < 5; i++) M<u64>(a[i]) = i == 4 ? t : 0; return 1; } } };
static const Import usr6[] = { { "keybd_event", 4, zero }, { "ToAsciiEx", 6, FN { return call(findImport("user32.dll", "ToAscii"), { a[0], a[1], a[2], a[3], a[4] }); } }, { "MapVirtualKeyExA", 3, FN { return call(findImport("user32.dll", "MapVirtualKeyA"), { a[0], a[1] }); } }, { "FrameRect", 3, one }, { "SetDlgItemTextA", 3, one } };
static const Import gdi6[] = { { "AddFontResourceA", 1, FN { say("font file %s", S(a[0])); return 1; } }, { "RemoveFontResourceA", 1, one }, { "SetMapMode", 2, one }, { "GdiFlush", 0, one } };
static const Import ole6[] = { { "CoTaskMemFree", 1, FN { if (a[0]) gfree(a[0]); return 0; } }, { "StringFromCLSID", 2, FN { std::string s = "{" + uuidText(a[0]) + "}"; u32 t = galloc((u32)s.size() * 2 + 2); for (size_t i = 0; i <= s.size(); i++) M<u16>(t + 2 * (u32)i) = (u8)s.c_str()[i]; M(a[1]) = t; return 0; } } };
static const Import ds12[] = { { "#12", 3, FN { return 0x88780078; } } };   // no microphone
// ==== Fable ====
static const Import kern7[] = {
	{ "GetFileSizeEx", 2, FN { u32 t = galloc(16); M(t) = 0; u32 lo = kf("GetFileSize", { a[0], t }); M(a[1]) = lo; M(a[1] + 4) = M(t); gfree(t); return lo != 0xFFFFFFFF || M(a[1] + 4); } }, { "ConvertThreadToFiber", 1, FN { say("fibers are asked for"); return 0; } }, { "EnumResourceNamesA", 4, zero }, { "SleepEx", 2, FN { if (a[1] && runLater()) return 192; return call(findImport("kernel32.dll", "Sleep"), { a[0] }), 0; } },
	{ "OpenMutexW", 3, zero }, { "GetCPInfoExA", 3, FN { memset(P(a[2]), 0, 280); M(a[2]) = 1; M<u8>(a[2] + 4) = '?'; return 1; } }, { "DeviceIoControl", 8, zero }, { "GetConsoleOutputCP", 0, FN { return 437; } },
	{ "lstrcmpW", 2, FN { return (u32)wcscmp(P<wchar_t>(a[0]), P<wchar_t>(a[1])); } }, { "lstrcmpiW", 2, FN { return (u32)_wcsicmp(P<wchar_t>(a[0]), P<wchar_t>(a[1])); } },
	// reading with a function to call when done: done at once here, the call follows straight away
	{ "ReadFileEx", 5, FN { u32 o = a[3], t = galloc(16); M(t) = 0; kf("SetFilePointer", { a[0], M(o + 8), 0, 0 }); u32 r = kf("ReadFile", { a[0], a[1], a[2], t, 0 }), n = M(t); gfree(t); M(o) = 0; M(o + 4) = n; static int k; if (!k++) say("ReadFileEx is used"); later(a[4], r && (n || !a[2]) ? 0u : 38u, n, o); return 1; } }, { "WriteFileEx", 5, FN { u32 o = a[3], t = galloc(16); M(t) = 0; kf("SetFilePointer", { a[0], M(o + 8), 0, 0 }); kf("WriteFile", { a[0], a[1], a[2], t, 0 }); u32 n = M(t); gfree(t); later(a[4], 0, n, o); return 1; } } };
static const Import user7[] = { { "DialogBoxIndirectParamA", 5, zero }, { "PtInRect", 3, FN { u32 r = a[0]; return (int)a[1] >= (int)M(r) && (int)a[1] < (int)M(r + 8) && (int)a[2] >= (int)M(r + 4) && (int)a[2] < (int)M(r + 12); } }, { "IsDlgButtonChecked", 2, zero }, { "CharNextExA", 3, FN { return M<u8>(a[1]) ? a[1] + 1 : a[1]; } }, { "GetQueueStatus", 1, FN { return 0x00FF00FF; } }, { "wvsprintfW", 3, FN { say("wvsprintfW is missing"); M<u16>(a[0]) = 0; return 0; } } };
static const Import imm7[] = { { "ImmSetConversionStatus", 3, one }, { "ImmSetOpenStatus", 2, one }, { "ImmSimulateHotKey", 2, zero } }; static const Import wave7[] = { { "waveOutGetNumDevs", 0, one }, { "waveOutMessage", 4, FN { return 8; } } };
static const Import reg7[] = { { "RegSetValueExW", 6, zero }, { "RegCreateKeyExW", 9, FN { return 5; } }, { "RegDeleteValueW", 2, FN { return 2; } } };
static const Import shell7[] = { { "SHGetFolderPathW", 5, FN { static const wchar_t d[] = L"C:\\SAVE"; static u32 seen; if (!(seen >> (a[1] & 31) & 1)) { seen |= 1u << (a[1] & 31); say("folder %u is asked for", a[1] & 255); } memcpy(P(a[4]), d, sizeof d); return 0; } } };
static const Import ole7[] = { { "CoFreeUnusedLibraries", 0, zero }, { "CoTaskMemAlloc", 1, FN { return galloc(std::max(1u, a[0])); } }, { "CoInitializeEx", 2, zero } };
// DirectSound's private list of devices (OpenAL asks for the name of the default one)
static u32 ksGet(u32* a) {   // this, set, id, instance, size, data, size, returned
	if (a[2] != 7 && a[2] != 3) { say("sound device property %u: none", a[2]); return 0x80070490; }
	static u32 d; if (!d) { d = galloc(256); memset(P(d), 0, 256); M(d) = 2; M(d + 8) = 0xDEF00000; M(d + 12) = 0x11CF9C6D; M(d + 16) = 0xAA00EDA9; M(d + 20) = 0x013E6A00; strcpy(P<char>(d + 64), "Speakers"); strcpy(P<char>(d + 80), "sound.sys"); strcpy(P<char>(d + 96), "sound"); M(d + 24) = d + 64; M(d + 28) = d + 80; M(d + 32) = d + 64; }
	u32 s = a[5]; M(d + 24) = d + 64; if (M(s)) call(M(s), { d, M(s + 4) }); if (a[7]) M(a[7]) = 8; return 0; }
static u32 sameObj(u32* a) { M(a[2]) = a[0]; return 0; }
static const Import ks[] = { { "QueryInterface", 3, sameObj }, { "AddRef", 1, one }, { "Release", 1, zero }, { "Get", 8, ksGet }, { "Set", 6, FN { return 0x80004001; } }, { "QuerySupport", 4, FN { M(a[3]) = 0; return 0x80070490; } } };
static const Import fac[] = { { "QueryInterface", 3, sameObj }, { "AddRef", 1, one }, { "Release", 1, zero }, { "CreateInstance", 4, FN { static u32 o; if (!o) { o = galloc(8); M(o) = makeVtable("SoundDevices", ks, 6); } M(a[3]) = o; return 0; } }, { "LockServer", 2, zero } };
static const Import dsCls[] = { { "DllGetClassObject", 3, FN { static u32 o; if (!o) { o = galloc(8); M(o) = makeVtable("ClassFactory", fac, 5); } M(a[2]) = o; return 0; } } };
static void initFable() { add("dsound.dll", dsCls); add("kernel32.dll", kern7); add("user32.dll", user7); add("imm32.dll", imm7); add("winmm.dll", wave7); add("advapi32.dll", reg7); add("shell32.dll", shell7); add("ole32.dll", ole7); add("wsock32.dll", sock2); }
extern "C" u32 g_resW, g_resH;
static void initUru() { add("winmm.dll", mmio); add("avifil32.dll", avi); add("wininet.dll", inet); add("advapi32.dll", reg); add("rpcrt4.dll", rpc); add("kernel32.dll", kern5); add("user32.dll", usr6); add("gdi32.dll", gdi6); add("ole32.dll", ole6); add("dsound.dll", ds12); }
void initNet(); void chooseHud(); void initHm() { chooseHud(); initFable(); initUru(); initNet(); add("dinput.dll", di3); add("kernel32.dll", kernel2); add("user32.dll", user3); add("user32.dll", user); add("kernel32.dll", kernel); add("dsound.dll", dsound); add("eax.dll", eax); add("winmm.dll", winmm); add("oleaut32.dll", ole4); add("winmm.dll", winmm3); add("user32.dll", user5); add("gdi32.dll", gdi2); add("kernel32.dll", kernel4); add("shell32.dll", shell2); add("comdlg32.dll", comdlg); add("iphlpapi.dll", iphlp); add("dsound.dll", ds8); add("eax.dll", eax8); add("kernel32.dll", wideK); add("user32.dll", wideU); add("user32.dll", user4); add("kernel32.dll", kernel3); add("winmm.dll", winmm2); add("comctl32.dll", comctl); add("shell32.dll", shell); add("ole32.dll", olecom); add("kernel32.dll", tick7); initPost(); }
int g_dump; void soundList() { }
int g_dumpDraws; void gfxStats() { } void uruStart(int) { }
// the C library's list of start functions; each one has to leave the stack and the saved registers as they were
extern "C" void game_014F1CBE(void); extern "C" void sub_014F1CBE(void) { u32 a = M(g_esp + 4), e = M(g_esp + 8), sp = g_esp, si = g_esi, di = g_edi, bx = g_ebx, bp = g_ebp; static int n;
	for (; a < e; a += 4) if (u32 f = M(a)) { g_esp = sp - 4; M(g_esp) = 0x14F1CD6; recomp_func_t fn = recomp_lookup(f); if (!fn) die("start function %08X is not there", f); fn(); if ((g_esp != sp || g_esi != si || g_edi != di || g_ebx != bx) && n++ < 30) say("start function %08X: stack %+d, esi %X>%X edi %X>%X ebx %X>%X ebp %X>%X", f, (int)(g_esp - sp), si, g_esi, di, g_edi, bx, g_ebx, bp, g_ebp); g_esp = sp; g_esi = si; g_edi = di; g_ebx = bx; g_ebp = bp; }
	g_esp = sp + 4; }

// ---- the "micro threads" of the quest scripts. The game keeps one stack for all of them and copies the used part in and out; 9D8650 then swaps the stack pointer. The game's own data can go on that way, but the translated code needs a real stack for every script: a fiber
struct Micro { void* fiber = nullptr; void* top = nullptr; }; static std::map<u32, Micro> s_micro; static thread_local void* s_mainFiber; static thread_local u32 s_inMicro; static thread_local void* s_mainTop;
extern "C" { void* recomp_cxx_swap_top(void*); void game_009D88D0(void); void game_009D8710(void); }
static const u32 MSP = 0x13CA898, MCUR = 0x13CA894;
static u32 pop() { u32 v = M(g_esp); g_esp += 4; return v; }
static void takeRegs() { M(g_fs_base) = pop(); g_edi = pop(); g_esi = pop(); g_ebp = g_seh_ebp = pop(); g_ebx = pop(); }
extern "C" void sub_009D8650(void);
static void CALLBACK microMain(void*) { takeRegs(); u32 f = pop(); recomp_func_t fn = recomp_lookup(f); if (!fn) die("script: unknown start %08X", f); fn(); g_esp += 4;   // the script itself; then what 9D8690 does
	g_ecx = M(MCUR); u32 done = M(M(g_ecx)); if (recomp_func_t d = recomp_lookup(done)) { g_esp -= 4; M(g_esp) = 0x9D869A; d(); } for (;;) { g_esp -= 4; M(g_esp) = 0x9D86A5; sub_009D8650(); } }
extern "C" void sub_009D8650(void) {
	u32 ecx = g_ecx; for (u32 v : { g_ebx, g_ebp, g_esi, g_edi, M(g_fs_base) }) { g_esp -= 4; M(g_esp) = v; } std::swap(g_esp, M(MSP));
	if (!s_mainFiber) { s_mainFiber = ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH); if (!s_mainFiber) s_mainFiber = GetCurrentFiber(); }
	if (s_inMicro) { auto& m = s_micro[s_inMicro]; s_inMicro = 0; m.top = recomp_cxx_swap_top(s_mainTop); SwitchToFiber(s_mainFiber); }
	else { u32 c = M(MCUR); auto& m = s_micro[c]; if (!m.fiber) { m.fiber = CreateFiberEx(65536, 4 << 20, FIBER_FLAG_FLOAT_SWITCH, microMain, nullptr); if (!m.fiber) die("no stack for a script (%u of them)", (u32)s_micro.size()); } s_inMicro = c; s_mainTop = recomp_cxx_swap_top(m.top); SwitchToFiber(m.fiber); }
	takeRegs(); g_esp += 4; g_ecx = ecx; }
static void dropMicro(u32 o) { auto i = s_micro.find(o); if (i == s_micro.end() || o == s_inMicro) return; if (i->second.fiber) DeleteFiber(i->second.fiber); s_micro.erase(i); }
extern "C" void sub_009D88D0(void) { dropMicro(g_ecx); game_009D88D0(); }
extern "C" void sub_009D8710(void) { game_009D8710(); dropMicro(g_eax); }

extern "C" void game_00B46C80(void); void watchWrite(u32 va, int times);
extern "C" void sub_00B46C80(void) { static const char* w = getenv("LIGHTS"); static int n; if (w && n++ < 6) { u32 o = g_ecx, t = M(o + 0x3C), i = M<u8>(o + 0xE0), e = t + 0x70 * i; std::string s; char b[40]; for (int k = 0; k < 28; k++) { snprintf(b, 40, " %.4g", M<float>(e + 4 * k)); s += b; } say("light set %X #%u of %X, mix %u with %u flags %X:%s", t, i, o, M<u8>(o + 0xE2), M<u8>(o + 0xE1), M<u8>(o + 0xE4), s.c_str()); if (n == 2) watchWrite(e, atoi(w)); } game_00B46C80(); }

extern "C" void game_00B23EA0(void); void whoCalls();
extern "C" void sub_00B23EA0(void) { static const bool w = getenv("LIGHTS") != nullptr; static int n; if (w && (n++ < 12 || n % 200 == 0) && n < 4000) { std::string s; char b[60]; for (int k = 0; k < 4; k++) { u32 a = M(g_esp + 4 + 4 * k); snprintf(b, 60, " | %.4g %.4g %.4g %.4g", M<float>(a), M<float>(a + 4), M<float>(a + 8), M<float>(a + 12)); s += b; } say("SETLIGHT %d%s", n, s.c_str()); whoCalls(); } game_00B23EA0(); }

extern "C" void game_00B484B0(void); extern "C" void sub_00B484B0(void) { static const char* w = getenv("THEME"); static int n; if (w && M(0x1436E8C)) { auto next = [](u32 o) { recomp_cpu k = g_cpu; g_ecx = o; u32 r = call(M(M(o) + 4), {}); g_cpu = k; return r; }; u32 o1 = M(M(0x1436E8C) + 0x198), o2 = next(o1); if (n == 0) say("theme owners: %X vt %X fn %X, %X vt %X fn %X", o1, M(o1), M(M(o1) + 4), o2, M(o2), M(M(o2) + 4)); if (n == 0) { u32 l = M(o2 + 0x1954), b0 = M(l), b1 = M(l + 4); say("KEYS list %X: %X..%X = %d", l, b0, b1, int(b1 - b0) / 0x1F4); for (u32 k = b0; k < b1 && k < b0 + 40 * 0x1F4; k += 0x1F4) { std::string s; char b[40]; for (int j = 0; j < 84; j++) { snprintf(b, 40, " %.3g", M<float>(k + 4 * j)); s += b; } say("KEY %s", s.c_str()); } for (u32 q = 0; q < 6; q++) { u32 v = M(o2 + 0x48) + 12 * q; say("SLOT %d: %X %X %X", (int)q, M(v), M(v + 4), M(v + 8)); } } u32 r = next(o2), e = M(r + 0x54); if (n++ % 150 == 0) { std::string s; char b[40]; for (int k = 0; k < 124; k++) { snprintf(b, 40, "%s%.4g", k % 4 ? " " : " | ", M<float>(e + 4 * k)); s += b; } say("THEME of %X at %X, ends %X:%s", r, e, M(r + 0x58), s.c_str()); } if (n > 3) watchWrite(e, atoi(w)); } game_00B484B0(); }

u32 s_acts;
// The game picks its controls by the name of a scheme; the one of the original Xbox is still in its data
#include "xscheme.inc"
// the settings hold two copies of the list, and the player's profile brings its own: the Xbox entries go in front of the keys and the mouse whenever they are not there
extern "C" void game_00411B90(void); extern "C" void sub_00411B90(void) { s_acts = g_ecx; game_00411B90(); }
void padActions() {
	static const bool off = getenv("NOPAD"); if (off || !s_acts) return; bool did = false;
	for (u32 o : { s_acts, s_acts - 12 }) { u32 b = M(o), n = (M(o + 4) - b) / 28; const u32 x = std::size(XSCHEME); if (!b || !n) continue; bool same = n >= x; for (u32 i = 0; same && i < x; i++) same = M(b + 28 * i) == XSCHEME[i][0] && M(b + 28 * i + 4) == 1 && M(b + 28 * i + 12) == XSCHEME[i][1]; if (same && (n == x || M(b + 28 * x + 4) != 1)) continue; while (n && M(b + 4) == 1) b += 28, n--; // an older list of the controller that the profile kept
		 recomp_cpu k = g_cpu; u32 q = call(0x14F16E9, { (n + x + 8) * 28 }); g_cpu = k; memset(P(q), 0, x * 28);
		for (u32 i = 0; i < x; i++) { M(q + 28 * i) = XSCHEME[i][0]; M(q + 28 * i + 4) = 1; M(q + 28 * i + 12) = XSCHEME[i][1]; } memcpy(P(q + 28 * x), P(b), n * 28); M(o) = q; M(o + 4) = q + 28 * (x + n); M(o + 8) = M(o + 4) + 8 * 28; did = true; }
	if (did) { recomp_cpu k = g_cpu; g_ecx = s_acts - 0x60; call(0x407370, {}); g_cpu = k; static int c; if (c++ < 10) say("controller entries added to the actions"); } }
extern "C" void game_00410820(void); extern "C" void sub_00410820(void) { game_00410820(); }
extern "C" void game_00408820(void); extern "C" void sub_00408820(void) { game_00408820(); }

// one more binding: action a by kind 2 (key) or 3 (mouse button)
void bindAction(u32 o, u32 a, u32 kind, u32 key, float x, float y) {
	u32 b = M(o), e = M(o + 4), n = (e - b) / 28; if (e + 28 > M(o + 8)) { recomp_cpu k = g_cpu; u32 q = call(0x14F16E9, { (n + 64) * 28 }); g_cpu = k; memcpy(P(q), P(b), n * 28); M(o) = b = q; M(o + 4) = e = q + n * 28; M(o + 8) = q + (n + 64) * 28; }
	M(e) = a; M(e + 4) = kind; M(e + 8) = kind == 2 ? key : 0; M(e + 12) = 0; M(e + 16) = kind == 3 ? key : 0; M<float>(e + 20) = x; M<float>(e + 24) = y; M(o + 4) = e + 28; }
void execCmd(const char* c) { u32 x, y; if (sscanf(c, "bind_%u_%u", &x, &y) == 2) { for (u32 o : { s_acts, s_acts - 12 }) bindAction(o, x, 2, y, 0, 0); }
	if (sscanf(c, "unbind_%u", &x) == 1) for (u32 o : { s_acts, s_acts - 12 }) for (u32 e = M(o); e < M(o + 4); e += 28) if (M(e + 8) == x) M(e + 8) = 118;
	if (strstr(c, "bind_")) { recomp_cpu k = g_cpu; g_ecx = s_acts - 0x60; call(0x407370, {}); g_cpu = k; } if (!strcmp(c, "asked")) actStats(); if (!strcmp(c, "acts")) { u32 o = s_acts; if (o) for (u32 e = M(o); e && e < M(o + 4); e += 0x1C) say("ACTION %u by %u: %d %d %d, %g %g", M(e), M(e + 4), M(e + 8), M(e + 12), M(e + 16), M<float>(e + 20), M<float>(e + 24)); } }

// the name of a control in hints and in the key list (ecx = entry of the action list, edx = where the text goes): the button of the controller, or the key
extern "C" void game_00446720(void); std::string keyName(u32, bool); std::string padName(u32 kind, u32 key);
extern "C" void sub_00446720(void) {
	u32 e = g_ecx, kind = M(e + 4); std::string n = padName(kind, kind == 1 ? M(e + 12) : kind == 3 ? M(e + 16) : M(e + 8)); if (n.empty() && kind == 2 && M(e + 8)) { static const u8 far_[] = { 199, 200, 201, 203, 205, 207, 208, 209, 210, 211 }; u32 k = M(e + 8); n = keyName(k >= 108 && k < 118 ? far_[k - 108] : k == 84 ? 87 : k == 85 ? 88 : k == 103 ? 157 : k == 106 ? 184 : k, false); }
	if (n.empty()) { game_00446720(); return; } static u32 room; if (!room) room = galloc(64); for (size_t i = 0; i <= n.size() && i < 31; i++) M<u16>(room + 2 * (u32)i) = i < n.size() ? (u8)n[i] : 0; recomp_cpu k = g_cpu; g_ecx = g_edx; call(0x99B800, { room }); g_cpu = k; g_eax = 1; g_esp += 8; }

// the joystick class ends its reading here: put the cross of the controller into its list of events, made the same way as its buttons
int crossChange(int&, bool); extern "C" void game_009E42E0(void); extern "C" void sub_009E42E0(void) {
	static u32 ev; u32 joy = g_ecx; if (M(joy) == 0x129EA7C) for (int what = 0, c = crossChange(what, true); c; c = crossChange(what, false)) { if (!ev) ev = galloc(0x40); recomp_cpu k = g_cpu; M<float>(ev + 0x34) = M<float>(joy + 0xD18); M<float>(ev + 0x38) = M<float>(joy + 0xD1C); g_ecx = ev; call(what == 1 ? 0xA04090 : what == 2 ? 0xA040D0 : 0xA04110, { (u32)c, 0, ev + 0x34, 0, 0 }); g_ecx = joy; call(0x9E41E0, { ev }); g_cpu = k; }
	game_009E42E0(); }

// which layout the HUD takes: the game still has the one of the original Xbox next to the one for the keyboard (tools/hud.py puts this word into the code)
extern "C" u32 g_guiName; u32 g_guiName = 0x123173C;
void chooseHud() { static const bool pc = getenv("PCHUD"); if (pc) return; g_guiName = galloc(32); strcpy((char*)P(g_guiName), "PLAYER_GUI_DEFAULT"); }

// ACTLOG=1: which actions the events set off, and who asks
void actStats() {}
extern "C" void game_00445BD0(void); extern "C" void sub_00445BD0(void) { game_00445BD0(); }
// the Xbox layout knows no mouse pointer: its picture is missing there, and the first movement in a scene fell over it. Take those values from the PC's layout
static void pointerPicture() { static bool done; const u32 d = M(0x13B878C); if (done || !d) return; done = true; if (g_guiName == 0x123173C) return;
	recomp_cpu k = g_cpu; u32 r = galloc(32); memset(P(r), 0, 32); g_ecx = r; call(0x99EBF0, { 0x123173C, ~0u }); u32 m = call(0x44C6B0, {}); g_ecx = m; call(0x43FF30, { r, r + 16 }); g_cpu = k; const u32 pc = M(r + 16);
	if (!pc) { say("no PC layout"); return; } if (getenv("ACTLOG")) for (u32 o = 0; o < 0xB40; o += 4) if (!M(d + o) && M(pc + o)) say("layout +%X: Xbox 0, PC %X (%g)", o, M(pc + o), M<float>(pc + o));
	for (u32 o : { 0xA98u, 0xA9Cu, 0xAA0u, 0xAA4u, 0xAA8u, 0xAACu }) if (!M(d + o)) M(d + o) = M(pc + o);
	for (u32 o = 0x7D0; o < 0x7FC; o += 4) if (!M(d + o)) M(d + o) = M(pc + o);   // the sign at the trigger buttons (button, arrow, plate): pressing LT or RT in the first village fell over the missing picture
	if (!M(d + 0x6EC)) M(d + 0x6EC) = M(pc + 0x6EC);
	// and everything else that is empty: in the Guild the user's game fell over the list of pictures at +708 (657580)
	for (auto [from, to] : { std::pair{ 0x1B8u, 0x1C8u }, { 0x1F8u, 0x210u }, { 0x5F4u, 0x640u }, { 0x700u, 0x728u } }) for (u32 o = from; o < to; o += 4) if (!M(d + o)) M(d + o) = M(pc + o); }
int g_asked; void stateLog() { static const bool l = getenv("STATELOG"); static double at; if (!l || clockMs() - at < 1000) return; at = (double)clockMs(); u32 a = M(0x13B86A0); say("state: gui %X, 86A0 %X (+24 %X), 8388 %X, 8790 %X, caa40 %X, asked %d", M(0x13B878C), a, a ? M(a + 0x24) : 0, M(0x13B8388), M(0x13B8790), M(0x13CAA40), g_asked); g_asked = 0; }
// "choose" opens what lies behind a row. A click also runs the row's own list of commands (+17C), and some rows, such as Return To Game, have nothing else
static int s_choose; extern "C" void game_0053D720(void); extern "C" void sub_0053D720(void) { const u32 row = g_ecx; game_0053D720(); if (!s_choose || M(row + 0x148) == 2) return;
	static const bool log = getenv("ACTLOG"); u32 l = M(row + 0x17C); if (log) say("chosen row %X, state %X, commands %X", row, M(row + 0x148), l); if (!l) return; recomp_cpu k = g_cpu; g_ecx = row; call(M(M(row) + 0x20C), { l }); g_cpu = k; }
// In the PC's menus A would be a click at the place of the pointer; the original menus take "choose" (command 4) from it
extern "C" void game_00687CF0(void); extern "C" void sub_00687CF0(void) { pointerPicture(); g_asked++; static const bool log = getenv("ACTLOG"); u32 v = M(g_esp + 4), r = M(g_esp), ev = M(g_esp + 8), ty = M(ev + 0x28); const bool pad = M(ev + 0x20) == 1; game_00687CF0();
	if (v == 25 && pad && (g_eax & 0xFF)) { recomp_cpu k = g_cpu; if (ty == 0x13) { u32 ui = call(0x41E5F2, {}); g_ecx = ui; s_choose = 1; call(M(M(ui)), { 4 }); s_choose = 0; } g_cpu = k; g_eax = 0; }
	if (log && (g_eax & 0xFF)) say("action %u by event %X button %X, for %X", v, ty, M(ev + 0xC), r); }
