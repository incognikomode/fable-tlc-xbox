// ini.inc: Windows' own small settings files, [section] key=value. AvP2 keeps the list of its saved games in one, Save0000.ini
#include <algorithm>
#include <filesystem>
bool textOf(const std::wstring&, std::string&); std::wstring savePath(const char*); std::wstring hostPath(const char*);
static std::string iniTrim(const std::string& s) { size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r"); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
static std::vector<std::string> iniRead(const char* file) {
	std::vector<std::string> L; for (auto& p : { savePath(file), hostPath(file) }) { std::string all; if (!textOf(p, all)) continue; size_t at = 0; while (at < all.size()) { size_t e = all.find('\n', at); if (e == std::string::npos) e = all.size(); std::string x = all.substr(at, e - at); if (!x.empty() && x.back() == '\r') x.pop_back(); L.push_back(x); at = e + 1; } break; } return L; }
// where a section starts and ends, and the line that holds the key (-1: none)
static bool iniFind(const std::vector<std::string>& L, const char* sec, const char* key, int& from, int& to, int& at) { from = at = -1; to = (int)L.size(); for (int i = 0; i < (int)L.size(); i++) { std::string t = iniTrim(L[i]); if (!t.empty() && t[0] == '[') { if (from >= 0) { to = i; break; } size_t e = t.find(']'); if (e != std::string::npos && !_stricmp(iniTrim(t.substr(1, e - 1)).c_str(), sec)) from = i; } else if (from >= 0 && key && at < 0) { size_t e = t.find('='); if (e != std::string::npos && !_stricmp(iniTrim(t.substr(0, e)).c_str(), key)) at = i; } } return from >= 0; }
static u32 iniGet(u32* a) {   // (section, key, default, out, size, file)
	std::string v = a[2] ? S(a[2]) : ""; int f, t, k; if (a[0] && a[1]) { auto L = iniRead(S(a[5])); if (iniFind(L, S(a[0]), S(a[1]), f, t, k) && k >= 0) { v = iniTrim(L[k].substr(L[k].find('=') + 1)); if (v.size() > 1 && (v[0] == '"' || v[0] == '\'') && v.back() == v[0]) v = v.substr(1, v.size() - 2); } }
	if (!a[4]) return 0; u32 n = std::min<u32>((u32)v.size(), a[4] - 1); memcpy(P(a[3]), v.data(), n); M<u8>(a[3] + n) = 0; return n; }
static u32 iniSet(u32* a) {   // (section, key, value, file): no value deletes the key, no key the whole section
	if (!a[0]) return 1; auto L = iniRead(S(a[3])); int f, t, k; bool has = iniFind(L, S(a[0]), a[1] ? S(a[1]) : nullptr, f, t, k);
	if (!a[1]) { if (has) L.erase(L.begin() + f, L.begin() + t); } else if (!a[2]) { if (k >= 0) L.erase(L.begin() + k); } else { std::string x = std::string(S(a[1])) + "=" + S(a[2]); if (k >= 0) L[k] = x; else if (has) { while (t > f + 1 && iniTrim(L[t - 1]).empty()) t--; L.insert(L.begin() + t, x); } else { L.push_back("[" + std::string(S(a[0])) + "]"); L.push_back(x); } }
	std::wstring p = savePath(S(a[3])); std::error_code e; std::filesystem::create_directories(std::filesystem::path(p).parent_path(), e); FILE* o = _wfopen(p.c_str(), L"wb"); if (!o) { say("cannot write %s", S(a[3])); return 0; } bool good = true; for (auto& x : L) good &= fprintf(o, "%s\r\n", x.c_str()) > 0; good &= fclose(o) == 0; return good; }
