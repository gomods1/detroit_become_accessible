#include "features/autowalk.h"

#include <windows.h>

#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

#include "core/hooks.h"
#include "core/input.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "features/facing.h"
#include "features/prompts.h"
#include "features/rooms.h"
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
// A walk that found no path without the character moving at all is tried once more 2 s later: right after a
// scripted move (getting out of a car, 02C 2026-12-01) the engine finds no path from where it set the character;
// the same B a few seconds later walked into Ortiz's yard. Main thread.
bool g_pathRetried = false;
DWORD g_pathRetryAt = 0;
bool g_altMoved = false;  // the player moved during the current approach-point walk
// Floor below + 8 points at 1 m + 8 at 2.5 m (~7 s before doors / steering). The outer ring: 06MA Jericho
// (2026-11-28), Lucy sits in a cable-hung nook; no path to her or 1 m around her, the straight steer got stuck.
constexpr int kAlts = 1 + 16;
bool g_onFloorNext = false, g_onFloor = false;

// Extra places "near" the target (AddApproaches near=true): spots the level defines around a person who may be shut
// away (02C, 2026-12-02: Hank behind the police cordon; every ring point was inside the tape, and points on the line
// back to Connor lay on the road, not walkable; the cordon's own zones were reachable). Reaching one is not reaching
// the target: the walk ends with "stopped N m away".
bool g_extraNearNext = false, g_extraNear = false;
bool IsNearPoint(int k) { return g_extraNear && k >= kAlts; }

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
// The walk was retried after a step out of a doorway (once per destination).
bool g_steppedOut = false;
bool g_floorRetried = false;  // a raised target was retried at the player's floor height
// Go-tos the engine ended short after the player moved (resubmitted), and where the current one began.
int g_shortLegs = 0;
world::Vec3 g_legFrom{};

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

// Path probes while steering. Navmesh gaps the character can walk through: 05K Zlatko's house (2026-11-29), from
// the head of the basement stairs (-0.67, 3.20, -3.57) the engine found no path to any point of the hall beyond it
// (a nav blocker, likely "MPWall Stairs"), while from 1.5 m further, (0.54, 3.21, -2.84), the walk to Luther worked.
// While steering for a walk that had no path, a go-to to the target is tried again every 1.5 m walked; the first
// one that finds a path ends the steer and becomes the walk. Main thread.
// Stairs waypoints of the current walk (StairsChain).
std::vector<world::Vec3> g_via;
size_t g_viaIdx = 0;
bool g_viaTried = false, g_inVia = false;
DWORD g_viaMoveAt = 0;
world::Vec3 g_viaFrom{};  // where the stairs route began

bool g_probing = false;
DWORD g_probeArmed = 0, g_probeAt = 0;
world::Vec3 g_probeFrom{};
uintptr_t g_probeReq = 0, g_probeLoco = 0;
int g_probes = 0;
constexpr int kMaxProbes = 24;

void ArmProbe(const world::Vec3& me) {
    g_probing = true;
    g_probeArmed = g_probeAt = GetTickCount();
    g_probeFrom = me;
    g_probeReq = g_probeLoco = 0;
    g_probes = 0;
}

void EndProbe() {
    if (g_probeReq) CancelRaw(g_probeLoco, g_probeReq);
    g_probeReq = g_probeLoco = 0;
    g_probing = false;
}

void ProbeTick() {
    static DWORD last = 0;
    DWORD now = GetTickCount();
    if (now - last < 150) return;
    last = now;
    // The steer thread sets its flag when it starts: give it a moment.
    if (!facing::Steering() && now - g_probeArmed > 1500) {
        EndProbe();
        return;
    }
    world::Pose p;
    if (!world::PlayerPose(p)) return;
    if (g_probeReq) {
        bool err = false, pre = false;
        int st = StatusRaw(g_probeLoco, g_probeReq, err, pre);
        if (st < 0 || pre) {
            g_probeReq = g_probeLoco = 0;
            return;
        }
        if (st == 2 && !err) {  // a path: the walk goes on with this go-to
            LOG("autowalk: path found after steering (probe %d at (%.2f, %.2f, %.2f))", g_probes, p.pos.x, p.pos.y,
                p.pos.z);
            facing::CancelSteer();
            g_req = g_probeReq;
            g_loco = g_probeLoco;
            g_probeReq = g_probeLoco = 0;
            g_probing = false;
            g_started = g_lastMove = g_bestAt = now;
            g_bestDist = 1e9f;
            g_alt = 0;
            g_altMoved = false;
            g_viaTried = true;  // the stairs are behind; a later failure takes the ordinary ladder
            g_inVia = false;
            g_via.clear();
            g_last = g_startPos = p.pos;
            g_active = true;
            return;
        }
        if (err || st == 3 || st == 0 || now - g_probeAt > 1500) {
            CancelRaw(g_probeLoco, g_probeReq);  // hands the character back to the steer's keys
            g_probeReq = g_probeLoco = 0;
            g_probeFrom = p.pos;
        }
        return;
    }
    if (g_probes >= kMaxProbes || now - g_probeAt < 1500) return;
    if (std::hypot(p.pos.x - g_probeFrom.x, p.pos.z - g_probeFrom.z) < 1.5f &&
        std::fabs(p.pos.y - g_probeFrom.y) < 0.8f)
        return;
    uintptr_t ch = PlayerCharacter();
    int rc = ch ? StartRaw(ch, g_walkTarget.x, g_walkTarget.y, g_walkTarget.z, g_speed, g_probeReq, g_probeLoco) : 10;
    g_probeAt = now;
    ++g_probes;
    LOG("autowalk: steering; path probe %d from (%.2f, %.2f, %.2f): rc %d", g_probes, p.pos.x, p.pos.y, p.pos.z, rc);
    if (rc) g_probeReq = g_probeLoco = 0;
}

// No navmesh path although the player has walked there before (stairs refused while leading someone by the hand):
// steer along the player's own trail.
bool FollowTrail(const world::Vec3& me) {
    auto via = trail::Route(me, g_walkTarget);
    if (via.empty()) return false;
    LOG("autowalk: no path; following the walked trail (%zu points)", via.size());
    if (!g_quiet) speech::Say(text::Mod("walk_trail"));
    facing::SteerVia(via, g_walkTarget);
    ArmProbe(me);
    return true;
}

// A point to steer to first, across a navmesh gap near the player: the script-zone shape on the target's storey,
// 1.5-6 m away, most on the way to the target (05K, 2026-11-29: from the basement stairs' upper flight a straight
// line toward Luther ran into the stairwell wall; the hall's zone point (0.45, 3.57, -2.17) just past the stair
// head is the way). Only when the player is near the target's storey.
bool StepPoint(const world::Vec3& me, world::Vec3& out) {
    const world::Vec3& t = g_walkTarget;
    if (std::fabs(t.y - me.y) > 2.2f) return false;
    float best = 1e9f;
    for (auto& z : world::Zones())
        for (auto& s : z.shapes) {
            if (std::fabs(s.y - t.y) > 0.8f) continue;
            float d = std::hypot(s.x - me.x, s.z - me.z), toT = std::hypot(t.x - s.x, t.z - s.z);
            if (d < 1.5f || d > 6.0f || toT > std::hypot(t.x - me.x, t.z - me.z) + 1.0f) continue;
            if (d + toT < best) best = d + toT, out = s;
        }
    return best < 1e8f;
}

// Straight-line steering toward the walk's target, probing for a path as it goes (ProbeTick). After a stairs route
// it steers through the stair head first (05K: the go-to stalled at the foot of the upper flight, past the level's
// "zblocker Stairs (DET-88808)" navmesh blocker on the landing; a step point chosen from there lay behind the
// stairwell wall).
void SteerProbing(const world::Vec3& me) {
    std::vector<world::Vec3> via;
    world::Vec3 from = me, step;
    if (!g_via.empty()) {
        via.push_back(g_via.back());
        from = g_via.back();
    }
    if (StepPoint(from, step)) via.push_back(step);
    for (auto& v : via) LOG("autowalk: steering by (%.2f, %.2f, %.2f)", v.x, v.y, v.z);
    facing::SteerVia(via, g_walkTarget);
    ArmProbe(me);
}

// Stairs waypoints. The engine's planner gives up on long routes between storeys while every leg of them is
// walkable (05K Zlatko's house, 2026-11-29: no path from the basement machine to Luther in the living room, nor to
// the hall; walking to the stairs zones zStairsBasement02 (foot, y 0.71) then zStairsBasement01 (upper flight,
// y 2.19) and then to the target took Kara up). A walk toward another storey that finds no path first goes through
// the level's script zones named "...Stairs...", one shape at a time, each a step toward the target's height.
// (State: g_via... above ProbeTick.)
std::vector<world::Vec3> StairsChain(const world::Vec3& from, const world::Vec3& to) {
    std::vector<world::Vec3> pts, storey;  // stairs shapes; every other zone shape on the target's storey
    for (auto& z : world::Zones()) {
        std::string l = z.name;
        for (auto& c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
        // Stairs trigger zones ("zStairsMain01", "zStairsBasement02", "zblocker Stairs (DET-88808)": one or two
        // shapes), not room zones that merely contain the word ("Upstairs", "Corridor + Stairs": many floor shapes;
        // 05K, 2026-11-29: an "Upstairs" shape next to Kara was taken as the first step down).
        bool stairs = l.find("stair") != std::string::npos && z.shapes.size() <= 3 &&
                      l.find("upstairs") == std::string::npos && l.find("downstairs") == std::string::npos &&
                      l.find("corridor") == std::string::npos;
        if (!stairs) {
            for (auto& sh : z.shapes)
                if (std::fabs(sh.y - to.y) <= 0.8f) storey.push_back(sh);
            continue;
        }
        pts.insert(pts.end(), z.shapes.begin(), z.shapes.end());
    }
    const float dir = to.y > from.y ? 1.0f : -1.0f;
    const float lo = std::min(from.y, to.y) - 0.6f, hi = std::max(from.y, to.y) + 0.6f;
    std::vector<bool> used(pts.size());
    std::vector<world::Vec3> chain;
    world::Vec3 cur = from;
    while (chain.size() < 8) {
        int best = -1;
        float bd = 1e9f;
        for (size_t i = 0; i < pts.size(); ++i) {
            const auto& q = pts[i];
            // Not the foot of another staircase on the target's storey (05K: a hall stairs zone at y 3.53 had no
            // path from the basement flight; the stair head below comes after the chain).
            if (used[i] || q.y < lo || q.y > hi || std::fabs(q.y - to.y) < 0.8f) continue;
            // The first step may start level with the player (a stairs foot zone); every later one climbs (or
            // descends) toward the target.
            float prog = (q.y - cur.y) * dir;
            if (prog < (chain.empty() ? -0.6f : 0.3f)) continue;
            float h = std::hypot(q.x - cur.x, q.z - cur.z);
            if (h > 15.0f) continue;  // another staircase across the level
            float d = h + std::fabs(q.y - cur.y);
            if (d < bd) bd = d, best = int(i);
        }
        if (best < 0) break;
        used[best] = true;
        chain.push_back(pts[best]);
        cur = pts[best];
    }
    // The stair head: the target storey's zone point nearest the last stairs point (05K: "Hall" (-0.48, 3.21,
    // -4.14) above zStairsBasement01). Past it a navmesh gap may need steering (ProbeTick); from the head the steer
    // has a clear line into the room.
    if (!chain.empty() && std::fabs(chain.back().y - to.y) > 0.8f) {
        float bd = 3.0f;
        const world::Vec3* head = nullptr;
        for (auto& q : storey) {
            float d = std::hypot(q.x - cur.x, q.z - cur.z);
            if (d < bd) bd = d, head = &q;
        }
        if (head) chain.push_back(*head);
    }
    return chain;
}

// Starts a raw go-to for the current walk (a waypoint or the target); false when the engine refused it.
bool Resubmit(const world::Vec3& a, DWORD now) {
    uintptr_t ch = PlayerCharacter(), req = 0, loco = 0;
    int rc = ch ? StartRaw(ch, a.x, a.y, a.z, g_speed, req, loco) : 10;
    if (rc) return false;
    g_req = req;
    g_loco = loco;
    g_started = g_lastMove = g_bestAt = g_viaMoveAt = now;
    g_bestDist = 1e9f;
    g_altMoved = false;
    return true;
}

// Next stairs waypoint, or the walk's own target after the last one. Main thread.
void NextVia(DWORD now, const char* why) {
    // The previous go-to may still be walking: a request submitted over it waited (Kara stood on the landing).
    CancelRaw(g_loco, g_req);
    ++g_viaIdx;
    if (g_viaIdx < g_via.size()) {
        const auto& v = g_via[g_viaIdx];
        LOG("autowalk: stairs waypoint %zu/%zu (%.2f, %.2f, %.2f) after %s", g_viaIdx + 1, g_via.size(), v.x, v.y,
            v.z, why);
        if (Resubmit(v, now)) return;
    }
    g_inVia = false;
    g_alt = 0;
    // A route that never moved the player was not the way (05K, 2026-11-29: Kara inside a storeroom with its door
    // closed; every waypoint had no path, and the door search was then skipped as "after a stairs route"): the
    // ordinary ladder (approach points, door search) applies.
    world::Pose me;
    if (world::PlayerPose(me) && std::hypot(me.pos.x - g_viaFrom.x, me.pos.z - g_viaFrom.z) < 1.0f &&
        std::fabs(me.pos.y - g_viaFrom.y) < 0.5f) {
        LOG("autowalk: the stairs route did not move the player; dropping it");
        g_via.clear();
    }
    LOG("autowalk: stairs waypoints done (%s); walking to the target again", why);
    if (!Resubmit(g_walkTarget, now)) Stop("restart failed", "walk_failed");
}

// The game moving the character by itself (main thread). After some cutscenes a scripted step walks the character on
// for a few seconds once control is announced (06CB, 2026-11-30: out of Hank's car Connor walks onto the curb for
// 2.5 s after "SIGUE A HANK"); a go-to submitted meanwhile finds no path from any point, and the straight steer that
// follows fought the step and left him in the street behind an invisible kerb wall, W blocked for good. A walk asked
// for while the character moves with no move key held waits until they stand still (at most kHoldMaxMs).
world::Vec3 g_idlePos;
DWORD g_idleAt = 0, g_gameMovedAt = 0, g_holdSince = 0;
constexpr DWORD kStillMs = 400, kHoldMaxMs = 6000;

void TrackGameMotion(DWORD now) {
    if (g_active || facing::Steering() || now - g_idleAt < 100) return;
    const bool resync = now - g_idleAt > 400;  // after a walk or a steer: the last sample is stale
    g_idleAt = now;
    world::Pose p;
    if (!world::PlayerPose(p)) return;
    const float d = std::hypot(p.pos.x - g_idlePos.x, p.pos.z - g_idlePos.z);
    g_idlePos = p.pos;
    if (resync || d < 0.03f) return;  // under 0.3 m/s: standing
    for (int k : {'W', 'A', 'S', 'D'})
        if (input::Down(k)) return;
    g_gameMovedAt = now;
}

void Frame(void*) {
    TrackGameMotion(GetTickCount());
    if (g_retryAt && GetTickCount() >= g_retryAt && !g_active) {
        g_retryAt = 0;
        g_retrying = true;
        ::dbha::autowalk::WalkTo(g_walkTarget, g_walkName, g_arrive, g_onFloor);
        g_retrying = false;
    }
    bool start = false, cancel = false, quiet = false;
    world::Vec3 target;
    std::string name;
    const DWORD tnow = GetTickCount();
    {
        std::lock_guard lk(g_mu);
        if (g_pendingCancel) cancel = true, quiet = g_cancelQuiet;
        // TrackGameMotion: hold the start while the game moves the character; a cancel meanwhile drops it.
        bool hold = false;
        if (g_pendingStart && tnow - g_gameMovedAt < kStillMs && (!g_holdSince || tnow - g_holdSince < kHoldMaxMs)) {
            if (cancel) {
                g_pendingStart = false;
            } else {
                hold = true;
                if (!g_holdSince) {
                    g_holdSince = tnow;
                    LOG("autowalk: the game is moving the player; holding the walk to '%s'", g_name.c_str());
                }
            }
        }
        if (!hold) {
            if (g_holdSince && g_pendingStart)
                LOG("autowalk: held %lu ms for the game's own move", tnow - g_holdSince);
            g_holdSince = 0;
        }
        if (!hold && g_pendingStart) {
            start = true;
            target = g_target;
            name = g_name;
            g_walkTarget = g_target;
            g_walkName = g_name;
            g_arrive = g_arriveNext;
            g_onFloor = g_onFloorNext;
            g_look = g_lookNext;
            g_extra = g_extraNext;
            g_extraNear = g_extraNearNext;
            g_hasLook = g_hasLookNext;
            g_quiet = g_quietNext;
        }
        if (!hold) g_pendingStart = false;
        g_pendingCancel = false;
    }
    if (cancel && g_active) Stop("cancel", quiet ? nullptr : "walk_cancelled");
    if ((cancel || start) && g_probing) EndProbe();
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
        g_viaTried = g_inVia = false;
        g_pathRetried = false;
        g_pathRetryAt = 0;
        g_via.clear();  // a stale route disabled the door search of the next walk (05K storeroom door)
        g_active = true;
        world::Pose p;
        if (world::PlayerPose(p)) g_last = g_startPos = g_legFrom = p.pos;
        g_shortLegs = 0;
        if (!g_quiet) speech::Say(text::Format("walk_to", name));
        return;
    }
    if (!g_active) {
        if (g_probing) ProbeTick();
        return;
    }
    static DWORD lastCheck = 0;
    DWORD now = GetTickCount();
    if (now - lastCheck < 150) return;
    lastCheck = now;
    if (g_pathRetryAt) {
        if (LONG(now - g_pathRetryAt) < 0) return;
        g_pathRetryAt = 0;
        LOG("autowalk: trying the path again");
        if (!Resubmit(g_walkTarget, now)) Stop("restart failed", "walk_failed");
        return;
    }
    bool err = false, pre = false;
    int st = StatusRaw(g_loco, g_req, err, pre);
    world::Pose p;
    bool moved = false;
    const bool havePose = world::PlayerPose(p);
    if (havePose) {
        float dx = p.pos.x - g_last.x, dz = p.pos.z - g_last.z;
        if (dx * dx + dz * dz > 0.01f) {
            moved = true;
            g_altMoved = true;
            g_last = p.pos;
            g_lastMove = now;
        }
    }
    // Falling: a go-to can push the character through a wall off the level (05K, 2026-11-29). Nothing walks 3 m
    // below both its start and its destination; stop driving at once.
    if (havePose && p.pos.y < std::min(g_startPos.y, g_walkTarget.y) - 3.0f) {
        LOG("autowalk: player falling (y %.2f, start %.2f, target %.2f)", p.pos.y, g_startPos.y, g_walkTarget.y);
        g_inVia = false;
        Stop("falling", "walk_failed");
        return;
    }
    if (g_inVia) {  // on the way through the stairs waypoints (StairsChain)
        if (moved) g_viaMoveAt = now;
        const auto& v = g_via[g_viaIdx];
        if (st < 0) Stop("status crashed", "walk_failed");
        else if (pre) {
            g_inVia = false;
            Stop("preempted", nullptr);
        }
        else if (havePose && std::hypot(v.x - p.pos.x, v.z - p.pos.z) < 1.0f && std::fabs(v.y - p.pos.y) < 1.5f)
            NextVia(now, "reached");
        else if (err && now - g_started > 1000) NextVia(now, "no path");
        else if (st == 0 && now - g_started > 500) NextVia(now, "ended");
        else if (now - g_viaMoveAt > 5000) NextVia(now, "stalled");
        else if (now - g_started > 30000) NextVia(now, "timeout");
        return;
    }
    // Walking to an extra approach place (AddApproaches): that place is the destination now.
    const world::Vec3 dest = g_alt >= kAlts ? AltPoint(g_walkTarget, g_alt) : g_walkTarget;
    const bool onLine = g_alt > 0 && IsNearPoint(g_alt);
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
    else if (onLine && !err && havePose && std::hypot(dest.x - p.pos.x, dest.z - p.pos.z) <= 1.5f &&
             now - g_started > 300) {
        float rd = std::hypot(g_walkTarget.x - p.pos.x, g_walkTarget.z - p.pos.z);
        Stop("as close as the way goes", nullptr);
        if (!g_quiet) speech::SayEvent(ShortText(rd, g_walkTarget.y - p.pos.y));
        facing::Face(g_hasLook ? g_look : g_walkTarget);
    }
    else if (!onLine && tdist <= (g_alt && g_altMoved ? std::max(g_arrive, g_onFloor ? 2.0f : 3.0f) : g_arrive) &&
             now - g_started > 300) {
        Stop("within 2.5 m", "walk_arrived");
        facing::Face(g_hasLook ? g_look : g_walkTarget);  // the target's prompt is drawn only while it is on screen
    }
    else if (pre) Stop("preempted", nullptr);
    else if (err && !g_viaTried && g_alt == 0 && havePose && std::fabs(g_walkTarget.y - p.pos.y) > 2.2f &&
             now - g_started > 1500) {
        g_viaTried = true;  // once per walk; without stairs zones the approach points come next
        g_via = StairsChain(p.pos, g_walkTarget);
        g_viaIdx = 0;
        g_viaFrom = p.pos;
        if (!g_via.empty()) {
            const auto& v = g_via[0];
            LOG("autowalk: no path to another storey; stairs waypoint 1/%zu (%.2f, %.2f, %.2f)", g_via.size(), v.x,
                v.y, v.z);
            g_inVia = Resubmit(v, now);
        }
    }
    // After a stairs route the target's own spot is usually fine; the gap is on the way (ProbeTick). Unless the
    // target is shut away (05K, 2026-11-29: Alice in a closed cupboard; from the stair head the walk steered at her
    // and stuck for 30 s of the countdown, while an approach point beside the cupboard was reachable): approach
    // points are tried first once on the target's storey (failures cost 350 ms each).
    else if (err && g_alt + 1 < kAlts + int(g_extra.size()) &&
             // 3.5 m: a stairs chain can end on the upper flight, short of the landing (01MB, 2026-12-01: last
             // waypoint y 5.1, Carl's floor 6.5; the walk steered at Carl's bed from the stairs and stuck).
             (g_via.empty() || (havePose && std::fabs(g_walkTarget.y - p.pos.y) <= 3.5f)) &&
             now - g_started > (g_alt ? 350u : 1500u)) {
        // Next approach point (the old request is left to the engine: it may still reference it).
        world::Vec3 a = AltPoint(g_walkTarget, ++g_alt);
        uintptr_t ch = PlayerCharacter(), req = 0, loco = 0;
        int rc = ch ? StartRaw(ch, a.x, a.y, a.z, g_speed, req, loco) : 10;
        LOG("autowalk: no path; %s point %d (%.2f, %.2f, %.2f): rc %d", IsNearPoint(g_alt) ? "near" : "approach", g_alt,
            a.x, a.y, a.z, rc);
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
    else if (err && now - g_started > (g_alt ? 350u : 1500u) && !g_pathRetried && havePose && g_via.empty() &&
             std::hypot(p.pos.x - g_startPos.x, p.pos.z - g_startPos.z) < 0.3f) {
        g_pathRetried = true;
        CancelRaw(g_loco, g_req);
        // The planner cannot leave some spots (02C, 2026-12-02: Connor just out of the car; no path to Hank, to any
        // ring or line point, even 2 m away; waiting 2 s changed nothing, a step did). Step 1.2 m toward the
        // target, then the whole ladder again from there.
        float sdx = g_walkTarget.x - p.pos.x, sdz = g_walkTarget.z - p.pos.z, sd = std::hypot(sdx, sdz);
        if (sd > 2.0f) {
            world::Vec3 step = p.pos;
            step.x += sdx / sd * 1.2f;
            step.z += sdz / sd * 1.2f;
            LOG("autowalk: no path and not moved; stepping 1.2 m toward the target, then the path again");
            facing::Nudge(step, 900);
        } else {
            LOG("autowalk: no path and not moved; trying again in 2 s");
        }
        g_alt = 0;
        g_pathRetryAt = now + 2000;
    }
    else if (err && now - g_started > (g_alt ? 350u : 1500u)) {
        Stop("path error", nullptr);
        g_pathFailedAt = GetTickCount();
        // Another storey: a door is rarely the reason (the stairs are); the walked trail first.
        bool otherStorey = std::fabs(g_walkTarget.y - p.pos.y) > 2.2f;
        PathErrorHandler h = g_onPathError;
        // Closed doors between the player and the stairs come first (the room plan has doors on the way): the
        // trail runs into them (05K, 2026-11-29: from the big room the trail steer stopped at its closed door).
        if (otherStorey && g_via.empty() && h && !rooms::Plan(p.pos, rooms::GoalOnStorey(p.pos, g_walkTarget)).empty() &&
            h(g_walkTarget, g_walkName, g_arrive))
            return;
        if (otherStorey && FollowTrail(p.pos)) return;
        // After a stairs route: steer on and probe (a navmesh gap at the stair head, 05K); a door search there picked
        // "Reset Back Door" across the hall and pushed Kara off the level.
        if (g_via.empty() && h && h(g_walkTarget, g_walkName, g_arrive)) return;  // a door on the way first
        if (!otherStorey && FollowTrail(p.pos)) return;
        LOG("autowalk: no door on the way; steering");
        if (!g_quiet) speech::Say(text::Mod("walk_steer"));
        SteerProbing(p.pos);
    }
    else if (st == 0 && now - g_started > 500) {
        float d = tdist;
        if (onLine) {  // ended on the way to a line point: say how far the real target still is
            Stop("ended on the line", nullptr);
            if (!g_quiet && havePose)
                speech::SayEvent(ShortText(std::hypot(g_walkTarget.x - p.pos.x, g_walkTarget.z - p.pos.z),
                                           g_walkTarget.y - p.pos.y));
        } else if (d <= std::max(2.0f, g_arrive + 0.3f)) {
            Stop("arrived", "walk_arrived");
            facing::Face(g_hasLook ? g_look : g_walkTarget);
        } else if (g_shortLegs < 20 && havePose && std::hypot(p.pos.x - g_legFrom.x, p.pos.z - g_legFrom.z) > 0.4f &&
                   g_alt < kAlts && Resubmit(dest, now)) {
            // The engine ends some go-tos after a metre while the way goes on (06C, 2026-11-29: Connor holding Hank
            // up stopped every ~1 m, "Detenido a 4 metros", each B one more step): it moved, so walk on.
            ++g_shortLegs;
            g_legFrom = p.pos;
            LOG("autowalk: ended short after moving; walking on (leg %d)", g_shortLegs);
        } else {
            Stop("ended short", nullptr);
            if (!RetryStorey(g_walkTarget.y - p.pos.y) && !g_quiet) speech::SayEvent(ShortText(hdist, g_walkTarget.y - p.pos.y));
        }
    }
    else if (st == 3 && now - g_started > 1500) {  // 3 also = path not ready yet
        Stop("failed: steering instead", nullptr);
        if (FollowTrail(p.pos)) return;
        if (!g_quiet) speech::Say(text::Mod("walk_steer"));
        SteerProbing(p.pos);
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
        // Never moved, in a doorway: the character is wedged in the door frame (05K big room, 2026-11-29: the go-to
        // reported walking for 4 s without moving Kara, then every trail-steer detour stayed blocked, "Atascado").
        // Step 1.2 m out of the doorway on her side, then walk again.
        world::Vec3 out;
        const bool neverMoved = std::hypot(p.pos.x - g_startPos.x, p.pos.z - g_startPos.z) < 0.5f;
        if (!g_steppedOut && neverMoved && rooms::StepOut(p.pos, out)) {
            g_steppedOut = true;
            LOG("autowalk: did not move from a doorway; stepping out and walking again");
            facing::Nudge(out, 900);
            g_retryAt = now + 1400;  // a retry (g_retrying) keeps g_steppedOut
            return;
        }
        // Never moved anywhere else: the character stands on a spot the planner cannot leave (06CB, 2026-11-29: after
        // a walk to an entity parked at the world origin, every go-to "walked" 4 s without moving Connor; 3 m of W
        // and the same walk worked). Step 1.2 m straight toward the target, then walk again, once per destination.
        if (!g_steppedOut && neverMoved && hdist > 2.0f) {
            g_steppedOut = true;
            world::Vec3 step = p.pos;
            step.x += tdx / hdist * 1.2f;
            step.z += tdz / hdist * 1.2f;
            LOG("autowalk: did not move; stepping 1.2 m toward the target and walking again");
            facing::Nudge(step, 900);
            g_retryAt = now + 1400;
            return;
        }
        // A raised target on this storey (a locator at head height beside a person: 02C "Talk To Hank Recon", y 1.38
        // over a floor at 0.26, 2026-12-02): the engine's path ended in the next room, behind the wall, at the same x.
        // Once: walk again to the point on the player's floor below it.
        const float dyT = g_walkTarget.y - p.pos.y;
        if (!g_floorRetried && dyT > 0.6f && dyT <= 2.2f && hdist > std::max(g_arrive, 1.5f)) {
            g_floorRetried = true;
            g_walkTarget.y = p.pos.y;
            LOG("autowalk: raised target %.1f m above the floor; walking again to the floor below it", dyT);
            g_retryAt = now + 500;
            return;
        }
        // Another storey and the walk never got going: the engine's path leads onto something it cannot take (05M,
        // 2026-11-28: from the top of the up escalator toward "Escalator Down" Markus stood still through every
        // retry, while W along the down escalator took him down). Steer at the target instead.
        bool otherStorey = std::fabs(g_walkTarget.y - p.pos.y) > 2.2f;
        if (otherStorey && std::hypot(p.pos.x - g_startPos.x, p.pos.z - g_startPos.z) < 1.0f && hdist < 25.0f) {
            LOG("autowalk: stuck at the start toward another storey; steering");
            if (FollowTrail(p.pos)) return;
            if (!g_quiet) speech::Say(text::Mod("walk_steer"));
            SteerProbing(p.pos);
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
    g_extraNearNext = false;
    if (!g_retrying) g_storeyRetries = 0, g_steppedOut = false, g_floorRetried = false;  // a new destination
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
bool CurrentTarget(world::Vec3& out) {
    std::lock_guard lk(g_mu);
    if (!g_active) return false;
    out = g_walkTarget;
    return true;
}
void SetPathErrorHandler(PathErrorHandler h) { g_onPathError = h; }
bool PathFailedSince(unsigned long tick) { DWORD f = g_pathFailedAt; return f && f - tick < 0x80000000u; }

unsigned long StartedAt() { return g_active ? g_begun : 0; }

void AddApproaches(const std::vector<world::Vec3>& pts, bool near_) {
    std::lock_guard lk(g_mu);
    g_extraNext = pts;
    g_extraNearNext = near_;
}

void LookOnArrival(const world::Vec3& look) {
    std::lock_guard lk(g_mu);
    g_lookNext = look;
    g_hasLookNext = true;
}

}  // namespace dbha::autowalk
