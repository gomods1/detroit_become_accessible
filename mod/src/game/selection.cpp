#include "game/selection.h"

#include <windows.h>

#include <cstring>
#include <mutex>

#include "core/hooks.h"
#include "core/log.h"

namespace dbha::selection {
namespace {

// FUN_140b44fc0(scanner): per-frame scan of the registered locators (called from FUN_140b425e0, the scanner update).
// scanner +0xc8 rec* of the controller (rec+0x30 = config object: +0x80 SelectionMode, +0x84 SelectionRadius,
// +0x88 SelectionDelay, +0x90 SelectWithScreenQuad), +0xe4 reticle x,y (+0x1ec0 in screen-quad mode),
// +0x16f0 entry* array, +0x16f8 count<<1, +0x172c x min, +0x1730 y max, +0x173c x max, +0x1740 y min.
// Entry: +0x0 locator rec* (rec+0x20 -> char* name), +0xc distance, +0x10 / +0x14 screen x / y, +0x20 on screen.
constexpr uintptr_t kRvaScan = 0xb44fc0;

using ScanFn = void(__fastcall*)(uintptr_t scanner);
ScanFn o_Scan = nullptr;

std::mutex g_mu;
Snapshot g_snap;  // g_mu

template <class T>
bool Rd(uintptr_t a, T& out) {
    if (a < 0x10000) return false;
    __try {
        memcpy(&out, reinterpret_cast<const void*>(a), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
uintptr_t P(uintptr_t a) {
    uintptr_t v = 0;
    return Rd(a, v) ? v : 0;
}
float F(uintptr_t a) {
    float v = 0;
    return Rd(a, v) ? v : 0.0f;
}
bool Name(uintptr_t rec, char* out, size_t cap) {
    uintptr_t p = P(P(rec + 0x20));
    if (!p) return false;
    __try {
        size_t i = 0;
        for (; i + 1 < cap && reinterpret_cast<const char*>(p)[i]; ++i) out[i] = reinterpret_cast<const char*>(p)[i];
        out[i] = 0;
        return i > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void Read(uintptr_t s) {
    uintptr_t cfg = P(P(s + 0xc8) + 0x30);
    if (!cfg) return;
    Snapshot n;
    n.tick = GetTickCount();
    uint8_t quad = 0;
    Rd(cfg + 0x90, quad);
    Rd(cfg + 0x80, n.mode);
    n.radius = F(cfg + 0x84);
    n.delay = F(cfg + 0x88);
    uintptr_t r = s + (quad ? 0x1ec0 : 0xe4);
    n.rx = F(r);
    n.ry = F(r + 4);
    n.x0 = F(s + 0x172c);
    n.x1 = F(s + 0x173c);
    n.y0 = F(s + 0x1740);
    n.y1 = F(s + 0x1730);
    uintptr_t arr = P(s + 0x16f0);
    uint32_t cnt = 0;
    Rd(s + 0x16f8, cnt);
    cnt >>= 1;
    for (uint32_t i = 0; i < cnt && i < 64; ++i) {
        uintptr_t e = P(arr + i * 8);
        if (!e) continue;
        Target t;
        char nm[96];
        if (Name(P(e), nm, sizeof nm)) t.name = nm;
        t.dist = F(e + 0xc);
        t.x = F(e + 0x10);
        t.y = F(e + 0x14);
        uint8_t on = 0;
        Rd(e + 0x20, on);
        t.onScreen = on != 0;
        n.targets.push_back(std::move(t));
    }
    std::lock_guard lk(g_mu);
    // Discovery log: a new set of locators, or a change of which are on screen.
    static std::string last;
    std::string sig;
    for (auto& t : n.targets) sig += t.name + (t.onScreen ? "+" : "-");
    if (sig != last || n.tick - g_snap.tick > 3000) {
        last = sig;
        LOG("selection: reticle %.3f,%.3f rect x %.2f..%.2f y %.2f..%.2f radius %.3f delay %.2f mode %d, %zu locators",
            n.rx, n.ry, n.x0, n.x1, n.y0, n.y1, n.radius, n.delay, n.mode, n.targets.size());
        for (auto& t : n.targets)
            LOG("selection:   '%s' %s at %.3f,%.3f dist %.3g", t.name.c_str(), t.onScreen ? "on" : "off", t.x, t.y,
                t.dist);
    }
    g_snap = std::move(n);
}

void __fastcall My_Scan(uintptr_t s) {
    o_Scan(s);
    Read(s);
}

}  // namespace

void Init() { hooks::Install(kRvaScan, &My_Scan, &o_Scan, "ScreenSelection scan"); }

bool Get(Snapshot& out) {
    std::lock_guard lk(g_mu);
    if (!g_snap.tick || GetTickCount() - g_snap.tick > 500) return false;
    out = g_snap;
    return true;
}

}  // namespace dbha::selection
