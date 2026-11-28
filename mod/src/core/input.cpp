#include "core/input.h"

#include <cstring>

#include "core/log.h"

namespace dbha::input {
namespace {

uint8_t g_now[256], g_prev[256], g_rep[256];
DWORD g_downAt[256], g_lastRep[256];
HWND g_wnd = nullptr;

BOOL CALLBACK FindMain(HWND h, LPARAM out) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)) {
        *reinterpret_cast<HWND*>(out) = h;
        return FALSE;
    }
    return TRUE;
}

}  // namespace

HWND GameWindow() {
    if (g_wnd && IsWindow(g_wnd)) return g_wnd;
    HWND h = nullptr;
    EnumWindows(FindMain, reinterpret_cast<LPARAM>(&h));
    if (h && h != g_wnd) {
        char cls[128] = {}, title[128] = {};
        GetClassNameA(h, cls, sizeof cls);
        GetWindowTextA(h, title, sizeof title);
        LOG("input: game window %p class '%s' title '%s' thread %lu", h, cls, title,
            GetWindowThreadProcessId(h, nullptr));
    }
    return g_wnd = h;
}

bool GameInFront() {
    HWND h = GameWindow();
    return h && GetForegroundWindow() == h;
}

void Frame() {
    memcpy(g_prev, g_now, 256);
    bool front = GameInFront();
    DWORD now = GetTickCount();
    for (int vk = 1; vk < 256; ++vk) {
        bool d = front && (GetAsyncKeyState(vk) & 0x8000);
        g_now[vk] = d;
        g_rep[vk] = 0;
        if (d && !g_prev[vk]) {
            g_downAt[vk] = g_lastRep[vk] = now;
        } else if (d && now - g_downAt[vk] > 400 && now - g_lastRep[vk] > 70) {
            g_rep[vk] = 1;
            g_lastRep[vk] = now;
        }
    }
}

bool Down(int vk) { return vk > 0 && vk < 256 && g_now[vk]; }
bool PressedEdge(int vk) { return vk > 0 && vk < 256 && g_now[vk] && !g_prev[vk]; }
bool Pressed(int vk) { return vk > 0 && vk < 256 && g_now[vk] && (!g_prev[vk] || g_rep[vk]); }
bool Ctrl() { return g_now[VK_CONTROL]; }
bool Shift() { return g_now[VK_SHIFT]; }
bool Alt() { return g_now[VK_MENU]; }

}  // namespace dbha::input
