#include "features/assists.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "core/hooks.h"
#include "core/log.h"
#include "game/world.h"

namespace dbha::assists {
namespace {

std::atomic<float> g_factor{1.0f};

// GAME_CONFIG difficulty timer factors (handlers of SetDifficultyParTimerFactor_0..2 / SetDifficultyDialogTimerFactor_0..2
// at exe 0x1407a6a20..0x1407a6b10, verified by disassembly 2026-12-02). Read live: main menu 1/1/1 and 1/1/1; after
// loading 02C, PAR 1/1/1 and dialog 1/1/0.8 (the chapter's data sets them; the hardest difficulty gets less time).
constexpr unsigned kOffsets[] = {0x768, 0x76c, 0x770, 0x774, 0x778, 0x77c};
constexpr int kN = 6;
float g_base[kN];      // the game's own value
float g_written[kN];   // what the mod wrote last (a different value means the game set a new base)
bool g_haveBase[kN] = {};
uintptr_t g_inst = 0;

bool ReadF(uintptr_t a, float& v) {
    __try {
        v = *reinterpret_cast<volatile const float*>(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool WriteF(uintptr_t a, float v) {
    __try {
        *reinterpret_cast<volatile float*>(a) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's loader of the "ActionSettings" block (exe 0x1407aaf70, FUN_1407aaf70(float* block, data*): Par0..2,
// Dialog0..2, Mash0..2, VisibilityHelpDistance0..2), called from the GAME_CONFIG state loader (FUN_1407b36a0: also
// CurrentDifficulty, ScriptTimerFactor0..2) when a chapter or checkpoint loads. The action timings are set up from
// these factors as the chapter loads: a write afterwards came too late (02C car choice, 2026-12-02: x3 written 0.25 s
// after the load, the choice still lasted 5.2 s). Scale them as they are loaded.
constexpr uintptr_t kRvaActionSettingsLoad = 0x7aaf70;
using LoadFn = char(__fastcall*)(float*, void*);
LoadFn o_Load = nullptr;
char __fastcall My_Load(float* block, void* data) {
    char r = o_Load(block, data);
    const float f = g_factor;
    if (f != 1.0f && block) {
        __try {
            for (int i = 0; i < 6; ++i) {
                g_base[i] = block[i];  // the game's value; Tick keeps base x factor without scaling twice
                block[i] *= f;
                g_written[i] = block[i];
                g_haveBase[i] = true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        LOG("assists: settings loaded; PAR %.2f %.2f %.2f, dialog %.2f %.2f %.2f (x%.2f)", block[0], block[1], block[2],
            block[3], block[4], block[5], f);
    }
    return r;
}

}  // namespace

void Init() { hooks::Install(kRvaActionSettingsLoad, &My_Load, &o_Load, "difficulty action settings loader"); }

void SetTimeFactor(float factor) {
    if (!(factor >= 0.1f && factor <= 5.0f)) factor = 1.0f;  // below 1: dev measurements only
    g_factor = factor;
    LOG("assists: timed actions x%.2f", factor);
}

float TimeFactor() { return g_factor; }

void Tick() {
    static DWORD last = 0;
    DWORD now = GetTickCount();
    if (now - last < 250) return;
    last = now;
    uintptr_t inst = world::GameConfig();
    if (!inst) return;
    if (inst != g_inst) {  // a new config instance: forget what was written to the old one
        g_inst = inst;
        for (bool& h : g_haveBase) h = false;
    }
    const float f = g_factor;
    for (int i = 0; i < kN; ++i) {
        float v;
        if (!ReadF(inst + kOffsets[i], v)) return;
        if (!g_haveBase[i] || v != g_written[i]) {  // the game (a chapter load) set its own value
            if (g_haveBase[i] && v == g_base[i] && f == 1.0f) continue;
            g_base[i] = v;
            g_haveBase[i] = true;
            if (f != 1.0f) LOG("assists: +0x%x game value %.2f -> %.2f", kOffsets[i], v, v * f);
        }
        float want = g_base[i] * f;
        if (v != want) WriteF(inst + kOffsets[i], want);
        g_written[i] = want;
    }
}

}  // namespace dbha::assists
