#include "features/preconstruct.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <map>
#include <mutex>
#include <thread>

#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "features/analysis.h"
#include "features/gesture.h"
#include "features/prompts.h"
#include "game/as3bridge.h"
#include "game/gfx.h"
#include "game/selection.h"
#include "game/uiframe.h"
#include "game/world.h"

namespace dbha::preconstruct {
namespace {

struct Chunk {
    float start = 0, end = 0;
    bool ok = false, last = false;
};

struct Route {
    std::string name;  // locator dev name (its _Fail / _Succ suffix is never spoken)
    bool hasPos = false;
    world::Vec3 pos;
    float dist = 0;
};

std::mutex g_mu;
void* g_movie = nullptr;  // the timeline movie (g_mu)
uint32_t g_gen = 0;
bool g_shown = false;
std::map<int, Chunk> g_chunks;
int g_highlight = -1;
float g_progress = 0;
std::atomic<DWORD> g_progressAt{0};
std::vector<Route> g_routes;  // current section, nearest first (g_mu)
std::string g_sig;            // sorted locator names of the current section (g_mu)
int g_sel = -1;               // chosen route (g_mu)
int g_sections = 0;           // sections announced in this view (g_mu)
int g_numberBase = -1;        // added to the locators' section number (they start at N00 or N01) (g_mu)
std::atomic<DWORD> g_failAt{0};
std::atomic<DWORD> g_sectionAt{0};
std::string g_previewKey = "D", g_rewindKey = "A";  // drawn on the timeline (g_mu)
std::atomic<int> g_job{0};
std::atomic<int> g_aimJob{0};      // the route aim running (Tab)
std::atomic<int> g_aimDoneJob{0};  // the last aim that finished

bool ActiveLocked() { return g_shown && g_movie && uiframe::Generation(g_movie) == g_gen; }

void OnTrace(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 2) return;
    std::string tag = gfx::ToString(a[1]);
    if (tag.rfind("MP_TIMELINE_PRECONSTRUCT.", 0) != 0) return;
    std::string m = tag.substr(25);
    std::lock_guard lk(g_mu);
    if (m == "QDF_OnInitialize") {
        g_movie = movie;
        g_gen = uiframe::Generation(movie);
        g_chunks.clear();
        g_highlight = -1;
        g_progress = 0;
        g_routes.clear();
        g_sig.clear();
        g_sel = -1;
        g_sections = 0;
        g_numberBase = -1;
        g_shown = true;
        LOG("preconstruct: view opened");
    } else if (m == "QDF_onShow") {
        g_movie = movie;
        g_gen = uiframe::Generation(movie);
        g_shown = true;
    } else if (m == "QDF_onHide") {
        g_shown = false;
        LOG("preconstruct: view closed");
    }
    if (n < 3 || !gfx::IsObject(a[2])) return;
    const gfx::Value& d = a[2];
    if (m == "QDF_addChunk") {
        Chunk c;
        c.start = float(gfx::GetNumber(d, "start", 0));
        c.end = float(gfx::GetNumber(d, "end", 0));
        c.ok = gfx::GetBool(d, "successful", false);
        c.last = gfx::GetBool(d, "lastChunk", false);
        g_chunks[int(gfx::GetNumber(d, "chunkId", -1))] = c;
    } else if (m == "QDF_highlightChunk") {
        g_highlight = int(gfx::GetNumber(d, "chunkId", -1));
        LOG("preconstruct: chunk %d aimed at", g_highlight);
    } else if (m == "QDF_setProgress") {
        g_progress = float(gfx::GetNumber(d, "fProgressValue", 0));
        g_progressAt = GetTickCount();
    }
}

std::string Describe(const Route& r, int i, int n) {
    std::string where;
    world::Pose me;
    if (r.hasPos && world::PlayerPose(me)) {
        float vx = r.pos.x - me.pos.x, vz = r.pos.z - me.pos.z;
        float fwd = vx * me.fx + vz * me.fz, right = vx * -me.fz + vz * me.fx;
        float deg = std::atan2(right, fwd) * 57.29578f;
        char key[8];
        snprintf(key, sizeof key, "rel_%d", int(std::lround((deg < 0 ? deg + 360 : deg) / 45.0f)) % 8);
        where = text::Mod(key) + ", " + text::Plural("distance_m", int(std::lround(std::hypot(vx, vz))));
        float dy = r.pos.y - me.pos.y;
        int h = int(std::lround(std::fabs(dy)));
        if (h >= 1) where += ", " + text::Format(dy > 0 ? "prec_above" : "prec_below", text::Plural("distance_m", h));
    }
    std::string s = text::Format("prec_route", text::NofM(i + 1, n));
    return where.empty() ? s : s + " " + where;
}

int SectionNumber(const std::string& name) {  // "slPrec2_N02_Fail" -> 2
    size_t p = name.find("_N");
    return p == std::string::npos ? 0 : atoi(name.c_str() + p + 2);
}

// Watches the view after a key hold: ends once the timeline stops moving (or a section / failure / prompt shows).
bool Settled(DWORD t0, const std::string& sig0) {
    DWORD now = GetTickCount(), p = g_progressAt;
    bool moved = p && LONG(p - t0) > 0;
    {
        std::lock_guard lk(g_mu);
        if (!ActiveLocked() || g_sig != sig0) return true;
    }
    DWORD f = g_failAt, sec = g_sectionAt;
    if (f && LONG(f - t0) > 0) return true;
    // A section's routes shown again: the next one after a preview, or the branch point a rewind went back to
    // (05M second preconstruction, 2026-11-28: holding A on past it rewound to the first section).
    if (sec && LONG(sec - t0) > 0) return true;
    if (prompts::AnyVisible()) return true;
    return moved ? now - p > 1200 : now - t0 > 3000;
}

void HoldKey(const std::string& key, bool preview) {
    int job = ++g_job;
    std::string sig0;
    {
        std::lock_guard lk(g_mu);
        sig0 = g_sig;
    }
    const DWORD t0 = GetTickCount();
    LOG("preconstruct: holding %s (%s)", key.c_str(), preview ? "preview" : "rewind");
    gesture::Spec g;
    g.kind = gesture::kKey;
    g.behavior = gesture::kHold;
    g.key = key;
    g.maxHoldMs = 20000;
    g.finished = [t0, sig0, job] { return g_job != job || Settled(t0, sig0); };
    gesture::Perform(g);
    std::thread([t0, sig0, job, preview] {
        while (g_job == job && !Settled(t0, sig0) && GetTickCount() - t0 < 20000) Sleep(50);
        Sleep(400);  // the thought / next section shows a moment later
        if (g_job != job) return;
        DWORD f = g_failAt;
        bool failed = f && LONG(f - t0) > 0;
        bool active, same;
        {
            std::lock_guard lk(g_mu);
            active = ActiveLocked();
            same = g_sig == sig0;
        }
        LOG("preconstruct: %s ended (failed %d, same section %d, progress %.3f)", preview ? "preview" : "rewind", failed,
            same, g_progress);
        if (!active || !same || prompts::AnyVisible()) return;  // the next section / CALCULAR is announced
        if (preview && failed) speech::SayEvent(text::Mod("prec_failed"));
        if (preview) return;
        // A rewind let go just short of the branch: the game plays its way back ("GetBack_N01"), hides the routes
        // and waits before the branch until the preview key moves it on (05M, 2026-11-28: stuck with no routes until
        // D was pressed). Step forward until the routes show again.
        Sleep(1200);
        bool routes;
        {
            std::lock_guard lk(g_mu);
            routes = ActiveLocked() && !g_routes.empty();
        }
        if (g_job != job || routes) {
            if (routes) speech::Say(text::Mod("prec_rewound"));
            return;
        }
        std::string fwd;
        {
            std::lock_guard lk(g_mu);
            fwd = g_previewKey;
        }
        const DWORD t1 = GetTickCount();
        LOG("preconstruct: routes hidden after the rewind; stepping forward with %s", fwd.c_str());
        gesture::Spec g;
        g.kind = gesture::kKey;
        g.behavior = gesture::kHold;
        g.key = fwd;
        g.maxHoldMs = 4000;
        g.finished = [t1, job] {
            DWORD sec = g_sectionAt;
            return g_job != job || (sec && LONG(sec - t1) > 0);
        };
        gesture::Perform(g);
        for (; g_job == job && GetTickCount() - t1 < 4500; Sleep(50)) {
            DWORD sec = g_sectionAt;
            if (sec && LONG(sec - t1) > 0) break;
        }
        DWORD sec = g_sectionAt;
        LOG("preconstruct: forward step %s", sec && LONG(sec - t1) > 0 ? "showed the routes" : "did not show routes");
    }).detach();
}

}  // namespace

void Init() { as3::On("DBHA_trace", OnTrace); }

bool Active() {
    std::lock_guard lk(g_mu);
    return ActiveLocked();
}

bool HasRoutes() {
    std::lock_guard lk(g_mu);
    return ActiveLocked() && !g_routes.empty();
}

void Tick() {
    selection::Snapshot s;
    {
        std::lock_guard lk(g_mu);
        if (!ActiveLocked()) return;
    }
    if (!selection::Get(s)) {
        std::lock_guard lk(g_mu);
        g_routes.clear();  // between sections, or past the last one (CALCULAR)
        return;
    }
    std::vector<std::string> names;
    for (auto& t : s.targets) names.push_back(t.name);
    std::sort(names.begin(), names.end());
    std::string sig;
    for (auto& nm : names) sig += nm + ";";
    {
        std::lock_guard lk(g_mu);
        if (sig == g_sig && !g_routes.empty()) return;
    }
    if (names.empty()) return;
    // A new section: its routes, nearest first, with their world positions (the locators are SCRIPT_LOCATORs).
    std::vector<Route> routes;
    auto locs = world::Instances(world::kScriptLocator);
    world::Pose me;
    bool haveMe = world::PlayerPose(me);
    for (auto& nm : names) {
        Route r;
        r.name = nm;
        for (auto& e : locs)
            if (e.name == nm) {
                r.hasPos = true;
                r.pos = e.pos;
                break;
            }
        r.dist = r.hasPos && haveMe ? std::hypot(r.pos.x - me.pos.x, r.pos.z - me.pos.z) : 1e9f;
        routes.push_back(r);
    }
    std::stable_sort(routes.begin(), routes.end(), [](const Route& a, const Route& b) { return a.dist < b.dist; });
    int number = SectionNumber(names[0]), sections, n = int(routes.size());
    std::string key;
    {
        std::lock_guard lk(g_mu);
        bool first = g_sections == 0;
        g_routes = routes;
        g_sig = sig;
        g_sel = -1;
        sections = ++g_sections;
        if (g_numberBase < 0) g_numberBase = number == 0 ? 1 : 0;
        bool parsed = names[0].find("_N") != std::string::npos;
        number = parsed ? number + g_numberBase : sections;
        key = g_previewKey;
        for (auto& r : routes)
            LOG("preconstruct: section %d route '%s' %s (%.2f, %.2f, %.2f) %.1f m", number, r.name.c_str(),
                r.hasPos ? "at" : "(no position)", r.pos.x, r.pos.y, r.pos.z, r.dist);
        g_sectionAt = GetTickCount();
        std::string count = n == 1 ? text::Mod("prec_routes_1") : text::Format("prec_routes", std::to_string(n));
        speech::SayEvent(text::Format(first ? "prec_view" : "prec_section", std::to_string(number), count, key));
    }
}

void Next(int delta) {
    Route r;
    int i, n;
    {
        std::lock_guard lk(g_mu);
        n = int(g_routes.size());
        if (!ActiveLocked() || !n) {
            speech::Say(text::Mod("prec_none"));
            return;
        }
        g_sel = ((g_sel < 0 ? (delta > 0 ? -1 : 0) : g_sel) + delta + n) % n;
        i = g_sel;
        r = g_routes[i];
    }
    ++g_job;  // a running preview / rewind lets go
    speech::Say(Describe(r, i, n));
    int aim = ++g_aimJob;
    analysis::AimLocator(r.name, [aim](int res) {
        g_aimDoneJob = aim;
        if (res != 1) return;
        std::string key;
        {
            std::lock_guard lk(g_mu);
            key = g_previewKey;
        }
        speech::Say(text::Format("prec_aimed", key));
    });
}

void Enter() {
    std::string key;
    {
        std::lock_guard lk(g_mu);
        if (g_sel < 0 || g_sel >= int(g_routes.size())) {
            key.clear();
        } else {
            key = g_previewKey;
        }
    }
    if (key.empty()) {
        bool active, any;
        {
            std::lock_guard lk(g_mu);
            active = ActiveLocked();
            any = !g_routes.empty();
        }
        if (active && !any) return speech::Say(text::Mod("prec_none"));  // after a failed preview: rewind first
        return Next(1);
    }
    // Enter right after Tab: let the aim reach the route first, or the route aimed before is previewed again (05M,
    // 2026-11-28: Enter 1.6 s after Tab previewed the failed route a second time).
    int aim = g_aimJob;
    std::thread([key, aim] {
        for (DWORD t0 = GetTickCount(); g_aimDoneJob != aim && GetTickCount() - t0 < 8000; Sleep(50)) {}
        if (g_aimJob != aim) return;  // another Tab meanwhile: that one decides
        speech::Say(text::Mod("prec_preview"));
        HoldKey(key, true);
    }).detach();
}

void Rewind() {
    std::string key;
    {
        std::lock_guard lk(g_mu);
        if (!ActiveLocked()) return;
        key = g_rewindKey;
    }
    analysis::CancelAim();
    HoldKey(key, false);
}

void NoteThought(const std::string& key) {
    if (key.find("PRECFAIL") != std::string::npos || key.find("INVALIDPATH") != std::string::npos) {
        g_failAt = GetTickCount();
        LOG("preconstruct: failure thought %s", key.c_str());
    }
}

void NoteTimelineTexts(const std::vector<std::string>& t) {
    // The timeline draws the rewind and preview keys as single letters, rewind first ("00:000", "A", "D").
    std::vector<std::string> keys;
    for (auto& s : t) {
        std::string c = text::Clean(s);
        if (c.size() == 1 && isalnum((unsigned char)c[0])) keys.push_back(c);
    }
    if (keys.size() != 2) return;
    std::lock_guard lk(g_mu);
    if (g_rewindKey != keys[0] || g_previewKey != keys[1]) {
        g_rewindKey = keys[0];
        g_previewKey = keys[1];
        LOG("preconstruct: keys rewind %s, preview %s", g_rewindKey.c_str(), g_previewKey.c_str());
    }
}

}  // namespace dbha::preconstruct
