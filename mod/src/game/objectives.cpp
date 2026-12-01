#include "game/objectives.h"

#include <windows.h>

#include <cstring>
#include <mutex>

#include "core/hooks.h"
#include "core/log.h"

namespace dbha::objectives {
namespace {

constexpr uintptr_t kRvaSetTaskText = 0x91d120;  // FUN_14091d120 (build ecf52321..., PATCH_TARGETS.md)

using SetTaskTextFn = void(__fastcall*)(uint8_t* task, int state, const uint8_t* text, char markPending, char silent);
SetTaskTextFn o_SetTaskText = nullptr;

std::mutex g_mu;
std::vector<std::string> g_changed;  // g_mu

// A QDString: char* at +0x00 (null = empty), int length at +0x48.
bool ReadQdString(const uint8_t* s, std::string& out) {
    __try {
        const char* p = *reinterpret_cast<const char* const*>(s);
        int len = *reinterpret_cast<const int*>(s + 0x48);
        if (!p || len <= 0) {
            out.clear();
            return true;
        }
        if (len > 512) return false;
        out.assign(p, size_t(len));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void Capture(uint8_t* task, int state, const uint8_t* text, char markPending, char silent) {
    std::string now, before;
    if (!task || !text || state < 0 || state > 64) return;
    if (!ReadQdString(text, now) || now.empty()) return;
    if (!ReadQdString(task + 0xf8 + size_t(state) * 0x50, before)) return;
    if (now == before) return;  // the game returns early too: nothing changes
    static int logs = 0;
    if (logs++ < 200)
        LOG("objectives: task %p state %d '%s' (was '%s') pending %d silent %d", task, state, now.c_str(),
            before.c_str(), int(markPending), int(silent));
    // A task's result text ("THOUGHTS_0101M_WAKEUPVALIDATED" = "CARL SE HA DESPERTADO") is written into its slot when
    // the task is created, long before it is done (01MB, 2026-12-01: three results said at once before Carl woke).
    // The objective list says them when the game shows them done.
    if (now.size() > 9 && now.compare(now.size() - 9, 9, "VALIDATED") == 0) return;
    std::lock_guard lk(g_mu);
    for (auto& c : g_changed)
        if (c == now) return;  // the same text written to the task's other states
    if (g_changed.size() < 32) g_changed.push_back(now);
}

void __fastcall My_SetTaskText(uint8_t* task, int state, const uint8_t* text, char markPending, char silent) {
    // Pending or not: 06CB sets its EYE objective (after Hank's talk) with no pending flag, on every state, and
    // nothing showed it for 2 minutes (2026-12-01). Only ~10 such writes per chapter, none at the load; texts the
    // HUD already said are skipped by screens.
    Capture(task, state, text, markPending, silent);
    o_SetTaskText(task, state, text, markPending, silent);
}

}  // namespace

void Init() {
    hooks::Install(kRvaSetTaskText, &My_SetTaskText, &o_SetTaskText, "task text (objectives)");
}

std::vector<std::string> TakeChanged() {
    std::lock_guard lk(g_mu);
    std::vector<std::string> v;
    v.swap(g_changed);
    return v;
}

}  // namespace dbha::objectives
