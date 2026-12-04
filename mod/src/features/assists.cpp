#include "features/assists.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "core/hooks.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "features/choices.h"
#include "features/prompts.h"
#include "game/sequences.h"

namespace dbha::assists {
namespace {

std::atomic<float> g_factor{1.0f};
std::atomic<bool> g_slowed{false};

// The engine clock (exe global 0x142a171e0, vtable exe+1df63d0). Its tick FUN_1405c6010(clock), once a frame from
// FUN_1405c5e30, measures the real time elapsed (ms) and advances:
//   +0xa0 double  raw game clock (ms)              += elapsed
//   +0xa8 double  scaled game clock (ms)           += elapsed * (+0xec * +0xe4)
//   +0xd8 double  (+0xd4 * the scaled advance)
//   +0xb8 double  frame time (ms) = clamped advance of +0xa0
// +0xe4 is the time scale (SetTimeScale, the sequences' slow motion FUN_140a893b0). Every game timer runs from
// these: choice countdowns multiply +0xb8 by +0xe4 (FUN_140b5fcd0); timers flagged IgnoreTimeScale take +0xb8 alone
// (FUN_140873b80), as the fight QTEs inside a sequence's slow motion do (06CB warehouse, 2026-12-02: 1.0 s at any
// time scale). Slowing the clock's own advance slows both kinds. Verified by disassembly 2026-12-02.
//
// Tried first and dropped (2026-12-02): dividing the time scale +0xe4 while a timed action is drawn. It doubled the
// 02C car choice (5.7 -> 11.7 s) and the plain fight QTEs (1.3 -> 2.6 s), but not the QTEs inside the fight's own
// slow motion (they ignore the time scale), even with the sequence controller hooked.
constexpr uintptr_t kRvaClock = 0x2a171e0;
constexpr uintptr_t kRvaClockTick = 0x5c6010;
using TickFn = void(__fastcall*)(void*);
TickFn o_Tick = nullptr;

// --- More investigation time ---------------------------------------------------------------------------------
// Timer stages: a partner's "agenda" whose last stage ends the investigation when it finishes. Holding the stage's
// clip holds the time limit; the game itself does that while Connor is in a close-up (re/NAV_RE.md 9d, measured
// 2026-12-04: stage D's movie flags 0x1 -> 0x11, its time frozen for the whole close-up). sequences::SetHold does the
// same for the setting's minutes of free play.
// 02C Partners: Hank's agenda (Lua template fHankAgenda, extract/lua/0040d_10): stages A..D are NPC actions playing
// sequences. Measured 2026-12-04 (no analysis): A +12 s after "INVESTIGA LA ESCENA DEL CRIMEN", B +20 s, C +72 s,
// D +95 s, Hank leaves (0201C_sHouseHankLeave) D +158..171 s.
const std::vector<std::string> kTimerStages = {"0201C_sHouseHankAgendaD"};
std::atomic<int> g_investMinutes{0};

void __fastcall My_Tick(void* clock) {
    auto* c = reinterpret_cast<uint8_t*>(clock);
    if (!g_slowed) {
        o_Tick(clock);
        return;
    }
    double& raw = *reinterpret_cast<double*>(c + 0xa0);
    double& scaled = *reinterpret_cast<double*>(c + 0xa8);
    double& extra = *reinterpret_cast<double*>(c + 0xd8);
    double& frame = *reinterpret_cast<double*>(c + 0xb8);
    const double r0 = raw, s0 = scaled, e0 = extra;
    o_Tick(clock);
    const double k = 1.0 / g_factor;
    raw = r0 + (raw - r0) * k;
    scaled = s0 + (scaled - s0) * k;
    extra = e0 + (extra - e0) * k;
    frame *= k;
}

}  // namespace

void Init() {
    hooks::Install(kRvaClockTick, &My_Tick, &o_Tick, "engine clock tick");
}

void SetInvestigationMinutes(int minutes) {
    g_investMinutes = minutes < 0 ? 0 : minutes;
    sequences::SetHold(kTimerStages, g_investMinutes * 60.0);
    LOG("assists: investigation time +%d min", g_investMinutes.load());
}

int InvestigationMinutes() { return g_investMinutes; }

void Tick() {
    if (sequences::TakeHoldOver()) LOG("assists: extra investigation time used up");
    const bool want = g_factor > 1.0f && (choices::TimedShown() || prompts::TimedVisible());
    if (want == g_slowed.load()) return;
    g_slowed = want;
    LOG("assists: %s", want ? "timed action; game slowed" : "back to normal speed");
}

void SetTimeFactor(float factor) {
    if (!(factor >= 1.0f && factor <= 4.0f)) factor = 1.0f;
    g_factor = factor;
    LOG("assists: timed actions x%.2f", factor);
}

float TimeFactor() { return g_factor; }
bool Slowed() { return g_slowed; }

void DevDumpTime() {
    __try {
        const uintptr_t t = *reinterpret_cast<uintptr_t*>(hooks::Base() + kRvaClock);
        LOG("assists dev: clock %llx: raw %.1f scaled %.1f frame %.3f ms, scale %.3f x %.3f", (unsigned long long)t,
            *reinterpret_cast<double*>(t + 0xa0), *reinterpret_cast<double*>(t + 0xa8),
            *reinterpret_cast<double*>(t + 0xb8), *reinterpret_cast<float*>(t + 0xe4),
            *reinterpret_cast<float*>(t + 0xec));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void DevSetScale(float v) {
    __try {
        const uintptr_t t = *reinterpret_cast<uintptr_t*>(hooks::Base() + kRvaClock);
        LOG("assists dev: time scale %.3f -> %.3f", *reinterpret_cast<float*>(t + 0xe4), v);
        *reinterpret_cast<float*>(t + 0xe4) = v;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

}  // namespace dbha::assists
