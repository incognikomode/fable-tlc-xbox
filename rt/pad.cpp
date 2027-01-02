// pad.cpp: Fable with a controller. The PC game still has the control scheme of the original Xbox and a joystick class with both sticks; the controller plays that joystick.
#include "pad.h"
#include <algorithm>
#include <mutex>
void inKey(int, bool); void inMouse(int, int); void inButton(int, bool); extern int g_w, g_h, g_mx, g_my;
#include <cstdlib>
#include <chrono>
static std::mutex s_m; static Pad s_now; static bool s_any, s_front;   // s_front: the pointer has the buttons, the joystick stays silent
// the scheme's button numbers: 1 X, 2 Y, 3 black, 4 A, 5 B, 6 white, 7 LT, 8 RT, 9 start, 10 back, 11 and 12 the sticks pressed, 13-16 the cross
static const u32 BUTTON[] = { P_X, P_Y, P_RB, P_A, P_B, P_LB, P_LT, P_RT, P_MENU, P_VIEW, P_L3, P_R3, P_UP, P_DOWN, P_LEFT, P_RIGHT };
static const char* NAME[] = { "X", "Y", "RB", "A", "B", "LB", "LT", "RT", "Menu", "View", "Left stick pressed", "Right stick pressed", "Up", "Down", "Left", "Right", "Left stick", "Right stick" };
bool playing() { return false; } bool joyThere() { std::lock_guard g(s_m); return s_any; }
void padTick(const Pad& p, float) { std::lock_guard g(s_m); s_now = p; if (p.there) s_any = true; }
static u32 bits() { u32 b = s_now.there ? s_now.b : 0; if (s_now.there && s_now.lt > .35f) b |= P_LT; if (s_now.there && s_now.rt > .35f) b |= P_RT; return b; }
// what changed since the last reading, as DirectInput tells it: (place, value) pairs
int joyChanges(u32* out, int room) {
	std::lock_guard g(s_m); static u32 was; static int ax[4] = { -1, -1, -1, -1 }; int n = 0; u32 b = s_front ? 0 : bits();
	auto shape = [](float x, float y, int* o) { float l = std::sqrt(x * x + y * y); if (l < .2f) x = y = 0; else { float k = std::min(1.f, (l - .2f) / .72f) / l; x *= k; y *= k; } o[0] = std::clamp((int)((x + 1) * 32767.5f), 0, 65535); o[1] = std::clamp((int)((1 - y) * 32767.5f), 0, 65535); };
	int v[4]; shape(s_now.there ? s_now.lx : 0, s_now.there ? s_now.ly : 0, v); shape(s_now.there ? s_now.rx : 0, s_now.there ? s_now.ry : 0, v + 2); static const u32 AT[] = { 0, 4, 8, 0x14 };
	for (int i = 0; i < 4 && n < room; i++) if (v[i] != ax[i]) { out[2 * n] = AT[i]; out[2 * n++ + 1] = ax[i] = v[i]; }
	for (int i = 0; i < 12 && n < room; i++) if ((b ^ was) & BUTTON[i]) { out[2 * n] = 0x30 + i; out[2 * n++ + 1] = b & BUTTON[i] ? 0x80 : 0; was ^= BUTTON[i]; static int k; if (k++ < 40) say("joystick button %s %s", NAME[i], b & BUTTON[i] ? "down" : "up"); } return n; }
// the cross: the class has no words for it. Gives the button number and what happened: 1 pressed, 2 held (after a moment, so that a short press is one step), 3 let go; 0 when there is nothing more
int crossChange(int& what, bool first) {
	std::lock_guard g(s_m); static u32 was, told; static std::chrono::steady_clock::time_point since[16]; if (first) told = 0; u32 b = s_front ? 0 : bits(); auto now = std::chrono::steady_clock::now();
	for (int i = 12; i < 16; i++) { const u32 m = BUTTON[i]; if (told & m) continue; const bool d = b & m, w = was & m; if (!d && !w) continue; told |= m;
		if (d && !w) { was |= m; since[i] = now; what = 1; return i + 1; } if (!d) { was &= ~m; what = 3; return i + 1; } if (now - since[i] > std::chrono::milliseconds(350)) { what = 2; return i + 1; } }
	return 0; }
std::string padName(u32 kind, u32 key) { return kind == 1 && key && key <= std::size(NAME) ? NAME[key - 1] : ""; }
void joyState(u8*, u32) { } void listVars() { } bool menuPointer(int, int) { return false; } void pointerLog() { }

// front-end menus take only the mouse; while the hardware cursor shows, the controller drives it: a stick moves the pointer, A clicks, B is Escape, the cross and bumpers page
extern int g_w, g_h;
bool filmOn();
void padCursor(bool shown) {
	const bool film = filmOn(); static u32 eat; static bool skip;   // a film: A, B and Menu send Escape, which skips it; that press does nothing else afterwards
	std::lock_guard g(s_m); static bool was[4]; static float fx = -1, fy = -1; eat &= bits();
	if (film) { const bool d = bits() & (P_A | P_B | P_MENU); if (d && !skip) { inKey(0x1B, true); inKey(0x1B, false); } skip = d; eat |= bits(); s_front = true; return; } skip = false;
	if (shown) s_front = true; else if (!bits()) s_front = false;   // a button still held from the menu must not act in the game
	if (!shown || !s_now.there) { was[0] = was[1] = was[2] = was[3] = false; fx = -1; return; }
	if (fx < 0) { fx = g_w / 2.f; fy = g_h / 2.f; inMouse((int)fx, (int)fy); }
	float x = s_now.lx, y = s_now.ly; if (x * x + y * y < .08f) { x = s_now.rx; y = s_now.ry; } if (x * x + y * y < .08f) x = y = 0;
	static auto last = std::chrono::steady_clock::now(); auto tn = std::chrono::steady_clock::now(); float dt = std::min(.1f, std::chrono::duration<float>(tn - last).count()); last = tn;
	float sp = g_w * .6f * dt;   // by the clock, so that the speed is the same at any frame rate
	fx += x * sp; fy -= y * sp; fx = std::clamp(fx, 0.f, (float)g_w - 1); fy = std::clamp(fy, 0.f, (float)g_h - 1);
	if (x || y) inMouse((int)fx, (int)fy);
	if (static bool l = getenv("PADLOG"); l) { static int k; if (k++ % 60 == 0) say("pointer %.0f %.0f, game has %d %d, stick %.2f %.2f, dt %.4f", fx, fy, g_mx, g_my, x, y, dt); }
	u32 b = bits() & ~eat; auto edge = [&](u32 m, int i) { bool d = b & m; bool e = d && !was[i]; was[i] = d; return e; };
	bool a = b & P_A; if (a != was[0]) { was[0] = a; inButton(0, a); if (getenv("PADLOG")) { extern void say(const char*, ...); say("padCursor click %d shown=%d", (int)a, (int)shown); } }   // A held = left button held, for sliders
	if (edge(P_B, 1)) { inKey(0x1B, true); inKey(0x1B, false); }         // B = Escape (back)
	// the cross nudges the pointer a step, for lists
	u32 c = s_now.there ? s_now.b : 0; static u32 cw; float step = g_h / 16.f;
	if ((c & P_UP) && !(cw & P_UP)) { fy -= step; inMouse((int)fx, (int)fy); } if ((c & P_DOWN) && !(cw & P_DOWN)) { fy += step; inMouse((int)fx, (int)fy); }
	if ((c & P_LEFT) && !(cw & P_LEFT)) { fx -= step; inMouse((int)fx, (int)fy); } if ((c & P_RIGHT) && !(cw & P_RIGHT)) { fx += step; inMouse((int)fx, (int)fy); }
	cw = c;
}
extern "C" int padHold(void) { return joyThere(); }   // tools/hold.py: the lock-on works while the trigger is held
