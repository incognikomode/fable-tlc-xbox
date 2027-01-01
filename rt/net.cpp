// net.cpp: the network of the game (wsock32), on real sockets. Home network only: names other than our own are not looked up and nothing is sent to addresses outside it.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include "rt.h"
#pragma comment(lib, "ws2_32.lib")
#define FN [](u32* a) -> u32
static int s_err; static u32 no(int e) { s_err = e; return 0xFFFFFFFF; }
template <class T> static u32 res(T r) { if (r == (T)SOCKET_ERROR) { s_err = WSAGetLastError(); return 0xFFFFFFFF; } return (u32)r; }
static bool up() { static int r = -1; if (r < 0) { WSADATA w; r = WSAStartup(MAKEWORD(2, 2), &w); say("network: %s", r ? "not available" : "ready"); } return r == 0; }
static bool home(const void* p) { auto* s = (const sockaddr_in*)p; return p && s->sin_family == AF_INET && ntohl(s->sin_addr.s_addr) >> 24 == 127; }   // Uru: only this machine itself
// our own address on the home network: the one a packet to outside would leave from (nothing is sent for this)
static u32 ownAddress() { static u32 ip; if (ip) return ip; SOCKET s = socket(AF_INET, SOCK_DGRAM, 0); sockaddr_in t = {}; t.sin_family = AF_INET; t.sin_port = htons(9); t.sin_addr.s_addr = htonl(0xC0A8B201); int n = sizeof t; sockaddr_in o = {}; if (s != INVALID_SOCKET && !connect(s, (sockaddr*)&t, sizeof t) && !getsockname(s, (sockaddr*)&o, &n)) ip = o.sin_addr.s_addr; if (s != INVALID_SOCKET) closesocket(s); if (!ip) ip = htonl(INADDR_LOOPBACK); return ip; }
static u32 hostent_(const char* name) {
	static u32 h; if (!h) h = galloc(320); u32 ip = inet_addr(name); char me[128] = ""; gethostname(me, sizeof me); if (ip == INADDR_NONE) { if (_stricmp(name, me) && _stricmp(name, "localhost")) { say("network: %s is not looked up", name); s_err = WSAHOST_NOT_FOUND; return 0; } ip = _stricmp(name, me) ? htonl(INADDR_LOOPBACK) : ownAddress(); }
	strncpy(P<char>(h + 64), name, 200); M(h) = h + 64; M(h + 4) = h + 20; M<u16>(h + 8) = AF_INET; M<u16>(h + 10) = 4; M(h + 12) = h + 24; M(h + 20) = 0; M(h + 24) = h + 32; M(h + 28) = 0; M(h + 32) = ip; return h; }
static bool toHost(u32 g, fd_set& f) { FD_ZERO(&f); if (!g) return false; for (u32 i = 0; i < M(g) && i < 64; i++) FD_SET((SOCKET)M(g + 4 + 4 * i), &f); return true; }
static void toGuest(u32 g, fd_set& f) { if (!g) return; M(g) = f.fd_count; for (u32 i = 0; i < f.fd_count; i++) M(g + 4 + 4 * i) = (u32)f.fd_array[i]; }
static int pick(u32* a, fd_set* f) { bool r = toHost(a[1], f[0]), w = toHost(a[2], f[1]), e = toHost(a[3], f[2]); if (!f[0].fd_count && !f[1].fd_count && !f[2].fd_count) return 0; timeval t = {}; return select(0, r ? &f[0] : nullptr, w ? &f[1] : nullptr, e ? &f[2] : nullptr, &t); }
static const Import net[] = {
	{ "#1", 3, FN { return res(accept((SOCKET)(int)a[0], P<sockaddr>(a[1]), P<int>(a[2]))); } },
	{ "#2", 3, FN { u32 r = res(bind((SOCKET)a[0], P<sockaddr>(a[1]), (int)a[2])); auto* s = P<sockaddr_in>(a[1]); say("network: port %u %s", ntohs(s->sin_port), r ? "is taken" : "opened"); return r; } },
	{ "#3", 1, FN { return res(closesocket((SOCKET)a[0])); } },
	{ "#4", 3, FN { if (!home(P(a[1]))) return no(WSAENETUNREACH); return res(connect((SOCKET)a[0], P<sockaddr>(a[1]), (int)a[2])); } },
	{ "#6", 3, FN { return res(getsockname((SOCKET)a[0], P<sockaddr>(a[1]), P<int>(a[2]))); } },
	{ "#7", 5, FN { return res(getsockopt((SOCKET)a[0], (int)a[1], (int)a[2], P<char>(a[3]), P<int>(a[4]))); } },
	{ "#8", 1, FN { return _byteswap_ulong(a[0]); } }, { "#14", 1, FN { return _byteswap_ulong(a[0]); } }, { "#9", 1, FN { return _byteswap_ushort((u16)a[0]); } }, { "#15", 1, FN { return _byteswap_ushort((u16)a[0]); } },
	{ "#10", 1, FN { return inet_addr(S(a[0])); } },
	{ "#12", 3, FN { u_long v = M(a[2]); u32 r = res(ioctlsocket((SOCKET)a[0], (long)a[1], &v)); M(a[2]) = v; return r; } },
	{ "#13", 2, FN { return res(listen((SOCKET)a[0], (int)a[1])); } },
	{ "#16", 4, FN { return res(recv((SOCKET)a[0], P<char>(a[1]), (int)a[2], (int)a[3])); } },
	{ "#17", 6, FN { return res(recvfrom((SOCKET)a[0], P<char>(a[1]), (int)a[2], (int)a[3], P<sockaddr>(a[4]), P<int>(a[5]))); } },
	{ "#18", 5, FN { fd_set f[3]; int r = pick(a, f); if (!r) { u32 ms = a[4] ? M(a[4]) * 1000 + M(a[4] + 4) / 1000 : INFINITE; if (ms) { u32 c[4] = { a[0], a[1], a[2], a[3] }; block([c]() mutable { fd_set g[3]; return pick(c, g) != 0; }, ms); r = pick(a, f); } } if (r == SOCKET_ERROR) { s_err = WSAGetLastError(); return 0xFFFFFFFF; } if (!r) for (auto& x : f) FD_ZERO(&x); toGuest(a[1], f[0]); toGuest(a[2], f[1]); toGuest(a[3], f[2]); return (u32)r; } },
	{ "#19", 4, FN { return res(send((SOCKET)a[0], P<char>(a[1]), (int)a[2], (int)a[3])); } },
	{ "#20", 6, FN { if (!home(P(a[4]))) return a[2]; return res(sendto((SOCKET)a[0], P<char>(a[1]), (int)a[2], (int)a[3], P<sockaddr>(a[4]), (int)a[5])); } },
	{ "#21", 5, FN { return res(setsockopt((SOCKET)a[0], (int)a[1], (int)a[2], P<char>(a[3]), (int)a[4])); } },
	{ "#22", 2, FN { return res(shutdown((SOCKET)a[0], (int)a[1])); } },
	{ "#23", 3, FN { up(); SOCKET s = socket((int)a[0], (int)a[1], (int)a[2]); if (s == INVALID_SOCKET) { s_err = WSAGetLastError(); return 0xFFFFFFFF; } return (u32)s; } },
	{ "#52", 1, FN { up(); return hostent_(S(a[0])); } },
	{ "#57", 2, FN { up(); return res(gethostname(P<char>(a[0]), (int)a[1])); } },
	{ "#111", 0, FN { return (u32)s_err; } },
	{ "#115", 2, FN { if (!up()) return WSASYSNOTREADY; if (a[1]) { memset(P(a[1]), 0, 398); M<u16>(a[1]) = (u16)a[0]; M<u16>(a[1] + 2) = 0x0202; strcpy(P<char>(a[1] + 4), "WinSock 2.0"); strcpy(P<char>(a[1] + 261), "Running"); M<u16>(a[1] + 390) = 1024; M<u16>(a[1] + 392) = 65467; } return 0; } },
	{ "#116", 0, FN { return 0; } },
};
// winsock 2 numbers a few functions differently
static const Import net2[] = {
	{ "#2", 3, FN { sockaddr_in t; memcpy(&t, P(a[1]), sizeof t); t.sin_addr.s_addr = htonl(INADDR_LOOPBACK); u32 r = res(bind((SOCKET)a[0], (sockaddr*)&t, sizeof t)); say("network: port %u %s, this machine only", ntohs(t.sin_port), r ? "is taken" : "opened"); return r; } },
	{ "#10", 3, FN { u_long v = M(a[2]); u32 r = res(ioctlsocket((SOCKET)a[0], (long)a[1], &v)); M(a[2]) = v; return r; } },
	{ "#11", 1, FN { return inet_addr(S(a[0])); } }, { "#12", 1, FN { static u32 t; if (!t) t = galloc(20); in_addr i; i.s_addr = a[0]; strcpy(P<char>(t), inet_ntoa(i)); return t; } },
	{ "WSAIoctl", 9, FN { return no(WSAEOPNOTSUPP); } }, { "#51", 3, FN { return 0; } }, { "#55", 2, FN { return 0; } }, { "#56", 2, FN { return 0; } }, { "#112", 1, FN { s_err = (int)a[0]; return 0; } },
};
void initNet() { add("wsock32.dll", net); add("ws2_32.dll", net); add("ws2_32.dll", net2); }
