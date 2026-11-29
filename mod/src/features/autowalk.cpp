#include "features/autowalk.h"

#include <windows.h>

#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

#include "core/hooks.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "features/facing.h"
#include "features/prompts.h"
#include "features/trail.h"
#include "game/uiframe.h"

namespace dbha::autowalk {
namespace {
std::atomic<DWORD> g_pathFailedAt{0};  // last navmesh path failure (closed door, unreachable target)
std::atomic<PathErrorHandler> g_onPathError{nullptr};
std::string g_walkName;  // main thread copy of the walk's name


// RVAs (re/NAV_RE.md section 4)
constexpr uintptr_t kRvaHeapPtr = 0x2a14c70;   // engine heap used for go-to requests
constexpr uintptr_t kRvaHeapInit = 0x5a4520;   // creates it if null
constexpr uintptr_t kRvaHeapAlloc = 0x5a45c0;  // void* (heap, size, flags)
constexpr uintptr_t kRvaReqCtor = 0xc64c20;    // Req* (Req* mem)
constexpr uintptr_t kRvaGetLoco = 0xc60f50;    // CPN_LOCOMOTION* (CHARACTER*, bool create, bool activate)
constexpr uintptr_t kRvaSetSpeed = 0x75c7c0;   // void (loco, float)
constexpr uintptr_t kRvaSubmit = 0xc616e0;     // void (loco, Req*)
constexpr uintptr_t kRvaStatus = 0x75c810;     // int (loco): 0 none/finished, 1 walking, 2 arriving, 3 failed
constexpr uintptr_t kRvaPathError = 0x75c8a0;  // bool (loco)
// void (loco, bool): ends the go-to the way the game's own GOTO controller does (notifies the request, resets the
// path follower, clears loco+0x3d8, hands the character back to the player). Callers pass req+0xdf or 0.
constexpr uintptr_t kRvaStopGoTo = 0xc61e00;
constexpr uintptr_t kRvaGameConfig = 0x2a177b0;

using HeapInitFn = void(__fastcall*)();
using AllocFn = uintptr_t(__fastcall*)(uintptr_t heap, size_t size, uint64_t flags);
using CtorFn = uintptr_t(__fastcall*)(uintptr_t mem);
using GetLocoFn = uintptr_t(__fastcall*)(uintptr_t ch, char create, char activate);
using SpeedFn = void(__fastcall*)(uintptr_t loco, float speed);
using SubmitFn = void(__fastcall*)(uintptr_t loco, uintptr_t req);
using StatusFn = int(__fastcall*)(uintptr_t loco);
using ErrFn = bool(__fastcall*)(uintptr_t loco);
using StopFn = void(__fastcall*)(uintptr_t loco, char flag);

template <class F>
F Fn(uintptr_t rva) {
    return reinterpret_cast<F>(hooks::Base() + rva);
}

std::mutex g_mu;
bool g_pendingStart = false, g_pendingCancel = false, g_cancelQuiet = false;
// A walk that says nothing about its progress (a follow's re-walks: scanner::FollowTick); g_mu / main thread copy.
bool g_quietNext = false, g_quiet = false;
world::Vec3 g_target;
std::string g_name;

// main-thread state
uintptr_t g_req = 0, g_loco = 0;
DWORD g_started = 0;
DWORD g_begun = 0;  // the walk's first start (g_started restarts with each approach point)
std::atomic<bool> g_active{false};
world::Vec3 g_last;
world::Vec3 g_startPos;  // where the current walk began
DWORD g_lastMove = 0;
float g_speed = 1.0f;
world::Vec3 g_walkTarget;  // main thread copy
world::Vec3 g_lookNext, g_look;  // LookOnArrival (g_mu / main thread copy)
std::vector<world::Vec3> g_extraNext, g_extra;  // AddApproaches (g_mu / main thread copy)
bool g_hasLookNext = false, g_hasLook = false;
float g_arriveNext = 2.5f, g_arrive = 2.5f;
float g_bestDist = 1e9f;   // closest distance to the target so far
DWORD g_bestAt = 0;
// Approach points: a target the engine finds no path to is often not on the walkable floor (a person lying in bed,
// a thing on a table: the navmesh projection snaps it onto an island on top of the furniture). The walk is retried
// toward the floor below it, then toward points around it, before doors are tried.
int g_alt = 0;  // 0 = the target itself, 1.. = approach point index
bool g_altMoved = false;  // the player moved during the current approach-point walk
// Floor below + 8 points at 1 m + 8 at 2.5 m (~7 s before doors / steering). The outer ring: 06MA Jericho
// (2026-11-28), Lucy sits in a cable-hung nook; no path to her or 1 m around her, the straight steer got stuck.
constexpr int kAlts = 1 + 16;
bool g_onFloorNext = false, g_onFloor = false;

world::Vec3 AltPoint(const world::Vec3& t, int k) {
    if (k >= kAlts && k - kAlts < int(g_extra.size())) return g_extra[k - kAlts];  // AddApproaches
    // Objects on furniture: the floor below them; people upstairs: the same height (02K, 2026-11-27: Alice's point
    // lowered by 1.3 m led Kara down the stairs for a minute).
    float drop = g_onFloor ? 0.0f : 1.3f;
    if (k == 1) return {t.x, t.y - drop, t.z};
    float r = k <= 9 ? 1.0f : 2.5f;
    float a = float((k - 2) % 8) * 0.785398f;
    return {t.x + std::sin(a) * r, t.y - drop, t.z + std::cos(a) * r};
}

uintptr_t PlayerCharacter() {
    __try {
        uintptr_t gc = *reinterpret_cast<uintptr_t*>(hooks::Base() + kRvaGameConfig);
        uintptr_t inst = gc ? *reinterpret_cast<uintptr_t*>(gc + 0x160) : 0;
        if (!inst) return 0;
        uint32_t i = *reinterpret_cast<uint32_t*>(inst + 0x760);
        if (i >= 4) return 0;
        uintptr_t rec = *reinterpret_cast<uintptr_t*>(inst + 0x248 + i * 0x150);
        if (!rec || !((*reinterpret_cast<uint32_t*>(rec) >> 21) & 1)) return 0;
        return *reinterpret_cast<uintptr_t*>(rec + 0x30);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Returns 0 when submitted, else an error code for the log.
int StartRaw(uintptr_t ch, float x, float y, float z, float speed, uintptr_t& reqOut, uintptr_t& locoOut) {
    __try {
        uintptr_t base = hooks::Base();
        if (!*reinterpret_cast<uintptr_t*>(base + kRvaHeapPtr)) Fn<HeapInitFn>(kRvaHeapInit)();
        uintptr_t heap = *reinterpret_cast<uintptr_t*>(base + kRvaHeapPtr);
        uintptr_t mem = Fn<AllocFn>(kRvaHeapAlloc)(heap, 0x100, 0);
        if (!mem) return 1;
        uintptr_t req = Fn<CtorFn>(kRvaReqCtor)(mem);
        if (!req) return 2;
        float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1};
        memcpy(reinterpret_cast<void*>(req + 0x20), m, sizeof m);
        *reinterpret_cast<uint8_t*>(req + 0xdc) = 0;  // no arrival pose
        *reinterpret_cast<uint8_t*>(req + 0xe2) = 0;
        *reinterpret_cast<uint8_t*>(req + 0xe3) = 1;  // use the navmesh (HYPOTHESIS per NAV_RE)
        *reinterpret_cast<uint8_t*>(req + 0xe5) = 0;
        uintptr_t loco = Fn<GetLocoFn>(kRvaGetLoco)(ch, 1, 1);  // create and activate
        if (!loco) return 3;
        if (*reinterpret_cast<uint8_t*>(loco + 0x38) != 1) return 4;
        Fn<SpeedFn>(kRvaSetSpeed)(loco, speed);
        Fn<SubmitFn>(kRvaSubmit)(loco, req);
        reqOut = req;
        locoOut = loco;
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 99;
    }
}

int StatusRaw(uintptr_t loco, uintptr_t req, bool& err, bool& preempted) {
    __try {
        err = Fn<ErrFn>(kRvaPathError)(loco);
        preempted = *reinterpret_cast<uintptr_t*>(loco + 0x3d8) != req;
        return Fn<StatusFn>(kRvaStatus)(loco);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// Only while the locomotion component still points at our request: once the go-to has ended the engine may have
// freed it, and writing into it would corrupt the heap (suspected cause of a BEX64 fast-fail, 2026-11-25).
bool StillOurs(uintptr_t loco, uintptr_t req) {
    __try {
        return loco && req && *reinterpret_cast<uintptr_t*>(loco + 0x3d8) == req;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Writing req+0xdd (the old "cancel") only PAUSES the go-to: the engine keeps the request at loco+0x3d8, the
// character freezes mid-step and ignores the player's input (seen at Todd's front door, 2026-11-25). Stop it with
// the engine's own function instead, only while the request is still ours. Main thread only.
void CancelRaw(uintptr_t loco, uintptr_t req) {
    __try {
        if (loco && *reinterpret_cast<uintptr_t*>(loco + 0x3d8) == req) Fn<StopFn>(kRvaStopGoTo)(loco, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// A walk toward another storey that ends short is retried (02K, 2026-11-27: right after the programming wall the
// stairs were not walkable for a moment; "Detenido a 0 metros, arriba" under Alice's room).
int g_storeyRetries = 0;
DWORD g_retryAt = 0;
bool g_retrying = false;
constexpr int kStoreyRetries = 3;

// true when the walk is retried later instead of ending.
bool RetryStorey(float dy) {
    if (std::fabs(dy) <= 2.2f || g_storeyRetries >= kStoreyRetries) return false;
    ++g_storeyRetries;
    g_retryAt = GetTickCount() + 1500;
    LOG("autowalk: target on another storey; retry %d in 1.5 s", g_storeyRetries);
    return true;
}

void Stop(const char* why, const char* speechKey) {
    LOG("autowalk: stop (%s) after %lu ms", why, GetTickCount() - g_started);
    if (g_req) CancelRaw(g_loco, g_req);  // only while the locomotion still references our request
    g_req = g_loco = 0;  // the 0x100-byte request is leaked on purpose: the engine may still reference it
    g_active = false;
    if (speechKey && !g_quiet) speech::SayEvent(text::Mod(speechKey));
}

// "Stopped 3 m away" (+ ", upstairs" when the target is on another storey).
std::string ShortText(float hdist, float dy) {
    std::string s = text::Plural("walk_short", int(std::lround(hdist)));
    if (std::fabs(dy) > 2.2f) s += ", " + text::Mod(dy > 0 ? "floor_up" : "floor_down");
    return s;
}

// No navmesh path although the player has walked there before (stairs refused while leading someone by the hand):
// steer along the player's own trail.
bool FollowTrail(const world::Vec3& me) {
    auto via = trail::Route(me, g_walkTarget);
    if (via.empty()) return false;
    LOG("autowalk: no path; following the walked trail (%zu points)", via.size());
    if (!g_quiet) speech::Say(text::Mod("walk_trail"));
    facing::SteerVia(via, g_walkTarget);
    return true;
}

void Frame(void*) {
    if (g_retryAt && GetTickCount() >= g_retryAt && !g_active) {
        g_retryAt = 0;
        g_retrying = true;
        ::dbha::autowalk::WalkTo(g_walkTarget, g_walkName, g_arrive, g_onFloor);
        g_retrying = false;
    }
    bool start = false, cancel = false, quiet = false;
    world::Vec3 target;
    std::string name;
    {
        std::lock_guard lk(g_mu);
        if (g_pendingCancel) cancel = true, quiet = g_cancelQuiet;
        if (g_pendingStart) {
            start = true;
            target = g_target;
            name = g_name;
            g_walkTarget = g_target;
            g_walkName = g_name;
            g_arrive = g_arriveNext;
            g_onFloor = g_onFloorNext;
            g_look = g_lookNext;
            g_extra = g_extraNext;
            g_hasLook = g_hasLookNext;
            g_quiet = g_quietNext;
        }
        g_pendingStart = g_pendingCancel = false;
    }
    if (cancel && g_active) Stop("cancel", quiet ? nullptr : "walk_cancelled");
    if (start) {
        if (g_active) Stop("restart", nullptr);
        uintptr_t ch = PlayerCharacter();
        uintptr_t req = 0, loco = 0;
        int rc = ch ? StartRaw(ch, target.x, target.y, target.z, g_speed, req, loco) : 10;
        LOG("autowalk: start to (%.2f, %.2f, %.2f) '%s' speed %.2f: rc %d req %p loco %p", target.x, target.y,
            target.z, name.c_str(), g_speed, rc, (void*)req, (void*)loco);
        if (rc) {
            speech::SayEvent(text::Mod("walk_failed"));
            return;
        }
        g_req = req;
        g_loco = loco;
        g_started = g_lastMove = g_bestAt = GetTickCount();
        g_begun = g_started;
        g_bestDist = 1e9f;
        g_alt = 0;
        g_active = true;
        world::Pose p;
        if (world::PlayerPose(p)) g_last = g_startPos = p.pos;
        if (!g_quiet) speech::Say(text::Format("walk_to", name));
        return;
    }
    if (!g_active) return;
    static DWORD lastCheck = 0;
    DWORD now = GetTickCount();
    if (now - lastCheck < 150) return;
    lastCheck = now;
    bool err = false, pre = false;
    int st = StatusRaw(g_loco, g_req, err, pre);
    world::Pose p;
    bool moved = false;
    if (world::PlayerPose(p)) {
        float dx = p.pos.x - g_last.x, dz = p.pos.z - g_last.z;
        if (dx * dx + dz * dz > 0.01f) {
            moved = true;
            g_altMoved = true;
            g_last = p.pos;
            g_lastMove = now;
        }
    }
    // Walking to an extra approach place (AddApproaches): that place is the destination now.
    const world::Vec3 dest = g_alt >= kAlts ? AltPoint(g_walkTarget, g_alt) : g_walkTarget;
    float tdx = dest.x - p.pos.x, tdz = dest.z - p.pos.z;
    float hdist = std::sqrt(tdx * tdx + tdz * tdz);
    float tdist = hdist;
    // Another storey (targets sit up to ~1.3 m above their floor, storeys ~2.6 m apart): not there yet, whatever the
    // horizontal distance (Todd's guitar is right above the living room).
    if (std::fabs(dest.y - p.pos.y) > 2.2f) tdist += 100.0f;
    if (tdist < g_bestDist - 0.5f) {
        g_bestDist = tdist;
        g_bestAt = now;
    }
    // Every poll for the first 3 s of a walk, then every 2 s.
    static DWORD lastLog = 0;
    if (now - g_started < 3000 || now - lastLog > 2000) {
        lastLog = now;
        LOG("autowalk: status %d err %d preempted %d moved %d pos (%.2f, %.2f) dist %.1f", st, err, pre, moved,
            p.pos.x, p.pos.z, tdist);
    }
    if (st < 0) Stop("status crashed", "walk_failed");
    // Approach-point walks (the target itself is off the floor: bed, table) end within 3 m: the engine's snapped
    // spot beside the furniture may not be reachable exactly, and it then paces back and forth (Carl's bed).
    // People standing on the floor: 2 m (05K: Zlatko in a doorway; stopping 3 m away left Kara short of the spot
    // where his welcome scene starts).
    else if (tdist <= (g_alt && g_altMoved ? std::max(g_arrive, g_onFloor ? 2.0f : 3.0f) : g_arrive) &&
             now - g_started > 300) {
        Stop("within 2.5 m", "walk_arrived");
        facing::Face(g_hasLook ? g_look : g_walkTarget);  // the target's prompt is drawn only while it is on screen
    }
    else if (pre) Stop("preempted", nullptr);
    else if (err && g_alt + 1 < kAlts + int(g_extra.size()) && now - g_started > (g_alt ? 350u : 1500u)) {
        // Next approach point (the old request is left to the engine: it may still reference it).
        world::Vec3 a = AltPoint(g_walkTarget, ++g_alt);
        uintptr_t ch = PlayerCharacter(), req = 0, loco = 0;
        int rc = ch ? StartRaw(ch, a.x, a.y, a.z, g_speed, req, loco) : 10;
        LOG("autowalk: no path; approach point %d (%.2f, %.2f, %.2f): rc %d", g_alt, a.x, a.y, a.z, rc);
        if (rc == 0) {
            g_req = req;
            g_loco = loco;
            g_started = now;
            g_lastMove = g_bestAt = now;  // a new walk: judge its progress from now
            g_altMoved = false;
        } else {
            g_alt = kAlts;
        }
    }
    else if (err && now - g_started > (g_alt ? 350u : 1500u)) {
        Stop("path error", nullptr);
        g_pathFailedAt = GetTickCount();
        // Another storey: a door is rarely the reason (the stairs are); the walked trail first.
        bool otherStorey = std::fabs(g_walkTarget.y - p.pos.y) > 2.2f;
        if (otherStorey && FollowTrail(p.pos)) return;
        PathErrorHandler h = g_onPathError;
        if (h && h(g_walkTarget, g_walkName, g_arrive)) return;  // a door on the way is opened first
        if (!otherStorey && FollowTrail(p.pos)) return;
        LOG("autowalk: no door on the way; steering");
        if (!g_quiet) speech::Say(text::Mod("walk_steer"));
        facing::SteerTo(g_walkTarget);
    }
    else if (st == 0 && now - g_started > 500) {
        float d = tdist;
        if (d <= std::max(2.0f, g_arrive + 0.3f)) {
            Stop("arrived", "walk_arrived");
            facing::Face(g_hasLook ? g_look : g_walkTarget);
        } else {
            Stop("ended short", nullptr);
            if (!RetryStorey(g_walkTarget.y - p.pos.y) && !g_quiet) speech::SayEvent(ShortText(hdist, g_walkTarget.y - p.pos.y));
        }
    }
    else if (st == 3 && now - g_started > 1500) {  // 3 also = path not ready yet
        Stop("failed: steering instead", nullptr);
        if (FollowTrail(p.pos)) return;
        if (!g_quiet) speech::Say(text::Mod("walk_steer"));
        facing::SteerTo(g_walkTarget);
    }
    // Right below / above a target on another storey and no closer for 4 s: there (05M, 2026-11-28: graffiti high on
    // a wall; Markus paced under it for 100 s, moving all the time, so the standing-still rule never ended the walk).
    else if (std::fabs(g_walkTarget.y - p.pos.y) > 2.2f && hdist <= std::max(g_arrive, 2.5f) && now - g_bestAt > 4000) {
        Stop("under / over the target", nullptr);
        if (!g_quiet) speech::SayEvent(ShortText(hdist, g_walkTarget.y - p.pos.y));
        if (!prompts::AnyVisible()) facing::Face(g_hasLook ? g_look : g_walkTarget);
    }
    // Paths detour: 10 s without getting closer ends the walk, except toward another storey (the way to the stairs
    // leads away from a target right above), where only standing still counts.
    else if (now - g_lastMove > 4000 || (now - g_bestAt > 10000 && tdist < 100.0f)) {
        Stop("no progress", nullptr);
        // Another storey and the walk never got going: the engine's path leads onto something it cannot take (05M,
        // 2026-11-28: from the top of the up escalator toward "Escalator Down" Markus stood still through every
        // retry, while W along the down escalator took him down). Steer at the target instead.
        bool otherStorey = std::fabs(g_walkTarget.y - p.pos.y) > 2.2f;
        if (otherStorey && std::hypot(p.pos.x - g_startPos.x, p.pos.z - g_startPos.z) < 1.0f && hdist < 25.0f) {
            LOG("autowalk: stuck at the start toward another storey; steering");
            if (FollowTrail(p.pos)) return;
            if (!g_quiet) speech::Say(text::Mod("walk_steer"));
            facing::SteerTo(g_walkTarget);
            return;
        }
        if (RetryStorey(g_walkTarget.y - p.pos.y)) return;
        if (!g_quiet) speech::SayEvent(ShortText(hdist, g_walkTarget.y - p.pos.y));
        if (!prompts::AnyVisible()) facing::Face(g_hasLook ? g_look : g_walkTarget);  // turning would clear it
    }
}

}  // namespace

void Init() { uiframe::On(Frame); }

void QuietNext() {
    std::lock_guard lk(g_mu);
    g_quietNext = true;
}

void WalkTo(const world::Vec3& target, const std::string& name, float arrive, bool onFloor) {
    std::lock_guard lk(g_mu);
    g_onFloorNext = onFloor;
    g_hasLookNext = false;
    g_quietNext = false;
    g_extraNext.clear();
    if (!g_retrying) g_storeyRetries = 0;  // a new destination
    g_retryAt = 0;
    g_arriveNext = arrive;
    g_pendingStart = true;
    g_target = target;
    g_name = name;
}

namespace {
constexpr float kOfferNearM = 6.0f;
std::mutex g_resumeMu;
struct Last {
    world::Vec3 target;
    std::string name;
    float arrive = 2.5f;
    bool onFloor = false;
    DWORD cancelledAt = 0;
} g_lastCancelled;  // g_resumeMu
}  // namespace

void Cancel(bool quiet) {
    std::lock_guard lk(g_mu);  // the walk's fields are written under it
    if (g_active) {
        std::lock_guard rk(g_resumeMu);
        g_lastCancelled = {g_walkTarget, g_walkName, g_arrive, g_onFloor, GetTickCount()};
    }
    g_retryAt = 0;
    g_pendingCancel = true;
    g_cancelQuiet = quiet;
}

bool ResumeRecent(unsigned long withinMs) {
    Last l;
    {
        std::lock_guard rk(g_resumeMu);
        l = g_lastCancelled;
        g_lastCancelled.cancelledAt = 0;
    }
    if (!l.cancelledAt || GetTickCount() - l.cancelledAt > withinMs) return false;
    // Near the destination the offer is the destination's own (03K "Dialog Cashier": "1: HABLAR" shows only within
    // ~4 m of the counter; resuming walked Kara out of its range again and again).
    world::Pose p;
    if (world::PlayerPose(p)) {
        float dx = l.target.x - p.pos.x, dz = l.target.z - p.pos.z;
        if (dx * dx + dz * dz < kOfferNearM * kOfferNearM) {
            LOG("autowalk: offer near '%s'; not resuming", l.name.c_str());
            return false;
        }
    }
    LOG("autowalk: resuming the walk to '%s'", l.name.c_str());
    WalkTo(l.target, l.name, l.arrive, l.onFloor);
    return true;
}

bool Active() { return g_active; }
void SetPathErrorHandler(PathErrorHandler h) { g_onPathError = h; }
bool PathFailedSince(unsigned long tick) { DWORD f = g_pathFailedAt; return f && f - tick < 0x80000000u; }

unsigned long StartedAt() { return g_active ? g_begun : 0; }

void AddApproaches(const std::vector<world::Vec3>& pts) {
    std::lock_guard lk(g_mu);
    g_extraNext = pts;
}

void LookOnArrival(const world::Vec3& look) {
    std::lock_guard lk(g_mu);
    g_lookNext = look;
    g_hasLookNext = true;
}

}  // namespace dbha::autowalk
