// pad.h: the controller plays the mouse and the keys
#pragma once
#include "rt.h"
struct Pad { bool there = false; u32 b = 0; float lt = 0, rt = 0, lx = 0, ly = 0, rx = 0, ry = 0; };
enum : u32 { P_MENU = 1, P_VIEW = 2, P_A = 4, P_B = 8, P_X = 16, P_Y = 32, P_UP = 64, P_DOWN = 128, P_LEFT = 256, P_RIGHT = 512, P_LB = 1024, P_RB = 2048, P_L3 = 4096, P_R3 = 8192, P_LT = 1 << 20, P_RT = 1 << 21 };
void padTick(const Pad& p, float dt); bool playing();   // playing: in the world with no window open
