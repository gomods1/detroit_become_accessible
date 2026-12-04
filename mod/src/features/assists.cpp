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
// Script messages (re/NAV_RE.md 9c, read 2026-12-04): the scripts call CppCall(MESSAGE_SERVICE, "DispatchMessage",
// name); its handler FUN_1404509c0(service, args) copies the name (string record at *(args+0x40)+0x10: char* at +0,
// length at +0x48), looks the message up with FUN_14059b910(service+0x128, &name) (CRC32 of the bytes; the record's
// refcount +0x90 is raised), fires it with FUN_14059b770(record, &DAT_142b1a938, 0) (calls every listener), lowers the
// refcount and releases it with FUN_14059bae0(service+0x128, record). The service is FUN_1404368c0() (cached getter).
// The lookup finds or creates the record (FUN_14059bb90): a message nobody listens to fires nothing.
// THREADS (2026-12-04): sending from the engine clock tick (main thread, start of a frame) hung the game at once:
// the main thread spun on the message table's lock (+8, owner thread id; FUN_1405c4e20) while job workers spun too
// (dumps/s29_hang_invest.dmp). Messages are sent only at "safe points", inside the game's own messaging: the
// scripts' DispatchMessage (this hook, after the original) and the sequence events (sequences::SetSafePoint).
// Sequences start and stop every few seconds in a level, so a queued message goes out within seconds.
constexpr uintptr_t kRvaScriptDispatch = 0x4509c0;
constexpr uintptr_t kRvaMessageService = 0x4368c0;
constexpr uintptr_t kRvaMessageLookup = 0x59b910;
constexpr uintptr_t kRvaMessageFire = 0x59b770;
constexpr uintptr_t kRvaMessageRelease = 0x59bae0;
constexpr uintptr_t kRvaMessageFireData = 0x2b1a938;

struct Hold {
    const char* sequence;  // the timer stage: holding it holds the time limit
    const char* pause;
    const char* resume;
};
// 02C Partners: Hank's agenda (Lua template fHankAgenda, extract/lua/0040d_10): stages A..D are NPC actions playing
// sequences; the message controllers pause / resume the playing stage. Measured 2026-12-04 (no analysis): A +12 s
// after "INVESTIGA LA ESCENA DEL CRIMEN", B +20 s, C +72 s, D +95 s, Hank leaves (0201C_sHouseHankLeave) D +171 s.
constexpr Hold kHolds[] = {
    {"0201C_sHouseHankAgendaD", "HANK.AGENDA.PAUSE", "HANK.AGENDA.RESUME"},
};

std::atomic<int> g_investMinutes{0};
std::mutex g_msgMu;
std::vector<std::string> g_msgQueue;  // messages to send on the game thread (g_msgMu)
std::atomic<int> g_hold{-1};          // index in kHolds while holding
std::atomic<bool> g_gameHeld{false};  // the game's own pause of the held stage is on (budget not spent)
std::atomic<bool> g_repause{false};   // a script resumed the held stage: pause it again
std::atomic<bool> g_holdOver{false};  // the budget ran out (mod thread speaks)
std::atomic<uintptr_t> g_service{0};  // `this` of the scripts' DispatchMessage, captured from the game's own calls
std::atomic<bool> g_resumeDue{false};  // the budget ran out: send the resume at the next safe point
std::atomic<bool> g_pausePending{false};  // the hold's first PAUSE: retried at safe points until it is heard
std::atomic<DWORD> g_pauseSince{0};
double g_budgetMs = 0;                 // clock tick thread only (set before g_hold)

void SafePoint();

using DispatchFn = char(__fastcall*)(void*, void*, void*, void*);
DispatchFn o_ScriptDispatch = nullptr;

// 2 = fired, 1 = nobody listens (not fired), 0 = failed. Only at a safe point.
int Send(const std::string& name) {
    const uintptr_t b = hooks::Base();
    using LookupFn = uintptr_t(__fastcall*)(uintptr_t, void*);
    using FireFn = void*(__fastcall*)(uintptr_t, void*, void*);
    using ReleaseFn = uint64_t(__fastcall*)(uintptr_t, uintptr_t);
    alignas(16) uint8_t key[0x50] = {};
    *reinterpret_cast<const char**>(key) = name.c_str();
    *reinterpret_cast<uint32_t*>(key + 0x48) = uint32_t(name.size());
    __try {
        // The handler's own `this` (captured in My_ScriptDispatch). FUN_1404368c0 returns another object (a registry
        // entry): its +0x128 "table" had a lock that never came free (hangs, dumps/s29_hang_invest*.dmp).
        const uintptr_t svc = g_service;
        if (!svc) return 0;
        uintptr_t rec = reinterpret_cast<LookupFn>(b + kRvaMessageLookup)(svc + 0x128, key);
        if (!rec) return 0;
        // The record's listeners (+0x78: a list of the message controllers waiting for it; a stage's pair is started
        // by its OnSeqStart, which can come after the clip's StartMovie event: no listener 0.35 s after
        // 0201C_sHouseHankAgendaD started, 2026-12-04).
        const bool listened = *reinterpret_cast<uintptr_t*>(rec + 0x78) != 0;
        if (listened)
            reinterpret_cast<FireFn>(b + kRvaMessageFire)(rec, reinterpret_cast<void*>(b + kRvaMessageFireData), nullptr);
        *reinterpret_cast<int*>(rec + 0x90) -= 1;
        reinterpret_cast<ReleaseFn>(b + kRvaMessageRelease)(svc + 0x128, rec);
        return listened ? 2 : 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
const char* SendResult(int r) { return r == 2 ? "sent" : r == 1 ? "nobody listens" : "failed"; }

char __fastcall My_ScriptDispatch(void* svc, void* args, void* p3, void* p4) {
    if (g_service.exchange(reinterpret_cast<uintptr_t>(svc)) != reinterpret_cast<uintptr_t>(svc))
        LOG("assists: message service %p (FUN_1404368c0 gives %p)", svc,
            reinterpret_cast<void*>(reinterpret_cast<uintptr_t(__fastcall*)(void*, void*, void*, void*)>(
                hooks::Base() + kRvaMessageService)(nullptr, nullptr, nullptr, nullptr)));
    const int h = g_hold;
    if (h >= 0) {
        __try {
            uint8_t* s = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(args) + 0x40) + 0x10;
            const char* name = *reinterpret_cast<const char**>(s);
            if (name && strcmp(name, kHolds[h].pause) == 0) {
                g_gameHeld = true;
            } else if (name && strcmp(name, kHolds[h].resume) == 0) {
                g_gameHeld = false;
                g_repause = true;  // after the game's own resume has run
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    const char r = o_ScriptDispatch(svc, args, p3, p4);
    SafePoint();
    return r;
}

// Inside the game's own messaging (see THREADS above): queued messages, a re-pause, the final resume.
void SafePoint() {
    static thread_local bool inside = false;  // our own sends can run scripts that dispatch messages
    if (inside) return;
    inside = true;
    static std::atomic<DWORD> lastTid{0};
    const DWORD tid = GetCurrentThreadId();
    if (lastTid.exchange(tid) != tid) LOG("assists: safe point on thread %lu", tid);
    std::vector<std::string> q;
    {
        std::lock_guard lk(g_msgMu);
        q.swap(g_msgQueue);
    }
    for (auto& m : q) LOG("assists: message %s: %s", m.c_str(), SendResult(Send(m)));
    const int h = g_hold;
    if (h >= 0 && g_pausePending) {
        const int r = Send(kHolds[h].pause);
        const DWORD waited = GetTickCount() - g_pauseSince;
        if (r == 2 || waited > 20000) {
            g_pausePending = false;
            LOG("assists: %s %s after %lu ms: %s", kHolds[h].sequence, kHolds[h].pause, waited, SendResult(r));
        }
    }
    if (h >= 0 && g_repause.exchange(false))
        LOG("assists: %s resumed by a script; paused again: %s", kHolds[h].sequence, SendResult(Send(kHolds[h].pause)));
    if (h >= 0 && g_resumeDue.exchange(false)) {
        g_hold = -1;
        g_pausePending = false;
        LOG("assists: extra time over; %s %s: %s", kHolds[h].sequence, kHolds[h].resume,
            SendResult(Send(kHolds[h].resume)));
        g_holdOver = true;
    }
    inside = false;
}

// Clock tick (main thread), once a frame: the hold's budget (`advanceMs` = this frame's raw clock advance). Sends
// nothing (see THREADS).
void HoldFrame(double advanceMs) {
    if (g_hold < 0 || g_resumeDue) return;
    if (!g_gameHeld && advanceMs > 0 && advanceMs < 1000) g_budgetMs -= advanceMs;
    if (g_budgetMs <= 0) g_resumeDue = true;
}

void __fastcall My_Tick(void* clock) {
    auto* c = reinterpret_cast<uint8_t*>(clock);
    if (!g_slowed) {
        const double r0 = *reinterpret_cast<double*>(c + 0xa0);
        o_Tick(clock);
        HoldFrame(*reinterpret_cast<double*>(c + 0xa0) - r0);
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
    HoldFrame(raw - r0);
}

}  // namespace

void Init() {
    hooks::Install(kRvaClockTick, &My_Tick, &o_Tick, "engine clock tick");
    hooks::Install(kRvaScriptDispatch, &My_ScriptDispatch, &o_ScriptDispatch, "script DispatchMessage");
    sequences::SetSafePoint(&SafePoint);
}

void SetInvestigationMinutes(int minutes) {
    g_investMinutes = minutes < 0 ? 0 : minutes;
    LOG("assists: investigation time +%d min", g_investMinutes.load());
}

void OnSequence(const std::string& sequence) {
    const int minutes = g_investMinutes;
    if (minutes <= 0 || g_hold >= 0) return;
    for (int i = 0; i < int(std::size(kHolds)); ++i) {
        if (sequence != kHolds[i].sequence) continue;
        LOG("assists: %s started; holding it for %d min of play", sequence.c_str(), minutes);
        g_budgetMs = minutes * 60000.0;  // read by the clock tick only after g_hold is set
        g_gameHeld = false;
        g_repause = false;
        g_resumeDue = false;
        g_pauseSince = GetTickCount();
        g_pausePending = true;
        g_hold = i;
        // (dev only until it works: no player-facing line yet)
        return;
    }
}

void DevSendMessage(const std::string& name) {
    std::lock_guard lk(g_msgMu);
    g_msgQueue.push_back(name);
}

void Tick() {
    if (g_holdOver.exchange(false)) LOG("assists: extra investigation time used up");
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
