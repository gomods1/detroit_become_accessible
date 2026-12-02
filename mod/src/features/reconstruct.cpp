#include "features/reconstruct.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <map>
#include <mutex>
#include <string>
#include <thread>

#include "core/input.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "features/facing.h"
#include "features/gesture.h"
#include "features/prompts.h"
#include "game/as3bridge.h"
#include "game/gfx.h"
#include "game/uiframe.h"
#include "game/world.h"

namespace dbha::reconstruct {
namespace {

struct Highlight {
    float start = 0, duration = 0;
    std::string state;
};

struct Chunk {
    float start = 0, end = 0;
    int state = 0;
};

std::mutex g_mu;
void* g_movie = nullptr;  // the timeline movie (g_mu)
uint32_t g_gen = 0;
bool g_shown = false;
std::map<int, Highlight> g_events;  // (g_mu)
float g_progress = 0;               // (g_mu)
DWORD g_progressAt = 0;             // when the timeline last moved (g_mu)
bool g_tracking = false;            // MP_TIMELINE_TRACKING (memory video) rather than MP_TIMELINE_01 (g_mu)
std::map<int, Chunk> g_chunks;      // tracking: one per android's memory (g_mu)
bool g_found = false;               // tracking: the suspect's position was found (g_mu)
bool g_missing = false;             // tracking: this memory never shows the suspect (QDF_missingData) (g_mu)
// The game draws its exit ("Salir", QDF_showExit) only once every event is analysed: Tab does nothing before
// (02C body reconstruction, 2026-12-02: two silent Backspaces with 1 of 3 events found). (g_mu)
bool g_exitShown = false;
std::atomic<int> g_job{0};
std::atomic<bool> g_busy{false};
std::atomic<DWORD> g_openedAt{0};

bool ActiveLocked() { return g_shown && g_movie && uiframe::Generation(g_movie) == g_gen; }

void OnTrace(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 2) return;
    std::string tag = gfx::ToString(a[1]);
    bool tracking;
    std::string m;
    if (tag.rfind("MP_TIMELINE_01.", 0) == 0) tracking = false, m = tag.substr(15);
    else if (tag.rfind("MP_TIMELINE_TRACKING.", 0) == 0) tracking = true, m = tag.substr(21);
    else return;
    bool opened = false;
    {
        std::lock_guard lk(g_mu);
        // The tracking view calls QDF_OnInitialize twice (times, then clock hours): one opening.
        if (m == "QDF_OnInitialize" && !(ActiveLocked() && g_movie == movie)) {
            g_movie = movie;
            g_gen = uiframe::Generation(movie);
            g_tracking = tracking;
            g_events.clear();
            g_chunks.clear();
            g_found = false;
            g_missing = false;
            g_exitShown = false;
            g_progress = 0;
            g_progressAt = GetTickCount();
            g_shown = true;
            opened = true;
        } else if (m == "QDF_dataFound") {
            g_found = true;
            LOG("reconstruct: tracking data found");
        } else if (m == "QDF_missingData") {
            // Played to its end without the suspect: "EL SOSPECHOSO NO ESTÁ A LA VISTA. REVISA A OTRO ANDROIDE".
            g_missing = true;
            LOG("reconstruct: tracking data missing");
        } else if (m == "QDF_showExit") {
            g_exitShown = true;
        } else if (m == "QDF_onShow") {
            g_movie = movie;
            g_gen = uiframe::Generation(movie);
            g_shown = true;
        } else if (m == "QDF_onHide") {
            g_shown = false;
            LOG("reconstruct: view closed");
        }
        if (n >= 3 && gfx::IsObject(a[2])) {
            const gfx::Value& d = a[2];
            if (m == "QDF_addHighlight") {
                Highlight h;
                h.start = float(gfx::GetNumber(d, "start", 0));
                h.duration = float(gfx::GetNumber(d, "duration", 0));
                h.state = gfx::GetString(d, "state");
                int id = int(gfx::GetNumber(d, "id", -1));
                g_events[id] = h;
                LOG("reconstruct: event %d at %.3f + %.3f (%s)", id, h.start, h.duration, h.state.c_str());
            } else if (m == "QDF_addChunk") {
                Chunk c;
                c.start = float(gfx::GetNumber(d, "fStart", 0));
                c.end = float(gfx::GetNumber(d, "fEnd", 0));
                c.state = int(gfx::GetNumber(d, "iState", 0));
                g_chunks[int(gfx::GetNumber(d, "iChunkId", -1))] = c;
            } else if (m == "QDF_setProgress") {
                float v = float(gfx::GetNumber(d, "fProgressValue", g_progress));
                if (v != g_progress) g_progressAt = GetTickCount();
                g_progress = v;
            } else if (gfx::GetNumber(d, "id", -1) >= 0 && !gfx::GetString(d, "state").empty()) {
                // Any other call naming an event and a state (found once analysed).
                int id = int(gfx::GetNumber(d, "id", -1));
                auto it = g_events.find(id);
                if (it != g_events.end()) {
                    it->second.state = gfx::GetString(d, "state");
                    LOG("reconstruct: event %d now '%s' (%s)", id, it->second.state.c_str(), m.c_str());
                }
            }
        }
    }
    if (opened) {
        LOG("reconstruct: view opened (%s)", tracking ? "memory tracking" : "reconstruction");
        g_openedAt = GetTickCount();
        speech::SayEvent(text::Mod(tracking ? "tracking_view" : "reconstruct_view"));
    }
}

// Holds `key` until a prompt is drawn, the view closes, or the timeline has not moved for 1.5 s (its end, or the
// end of what this memory lets the player see).
void HoldUntilPrompt(int job, const char* key) {
    DWORD t0 = GetTickCount();
    auto stalled = [t0] {
        std::lock_guard lk(g_mu);
        DWORD now = GetTickCount();
        return now - t0 > 1500 && now - g_progressAt > 1500;
    };
    gesture::Spec g;
    g.kind = gesture::kKey;
    g.behavior = gesture::kHold;
    g.key = key;
    g.maxHoldMs = 30000;
    auto missing = [] {
        std::lock_guard lk(g_mu);
        return g_missing;
    };
    g.finished = [job, stalled, missing] {
        return g_job != job || prompts::AnyVisible() || !Active() || stalled() || missing();
    };
    gesture::Perform(g);
    while (g_job == job && !prompts::AnyVisible() && Active() && !stalled() && !missing() &&
           GetTickCount() - t0 < 30000)
        Sleep(30);
}

// The timeline is inside an event's span but its prompt is not drawn: the event is off screen (01C, 2026-12-01: "the
// father was holding something" is drawn only while the view is on his hand; the game's tutorial asks the player to
// move the camera). Turn the view through two rings around the character, low (the floor, a body) then at chest
// height, and stop as soon as the prompt is drawn. Finds what is there; the player analyses it with Enter.
bool SweepForPrompt(int job) {
    world::Pose me;
    if (!world::PlayerPose(me)) return false;
    float base = std::atan2(me.fx, me.fz);
    world::Pose cam;
    if (world::CameraPose(cam)) base = std::atan2(-cam.fx, -cam.fz);  // camera locator: view = -Z
    LOG("reconstruct: no prompt in the span; turning the view");
    for (int ring = 0; ring < 2; ++ring)
        for (int k = 0; k < 8; ++k) {
            if (g_job != job || !Active() || prompts::AnyVisible()) return prompts::AnyVisible();
            float a = base + k * 0.785398f, r = ring == 0 ? 1.5f : 3.5f;
            world::Vec3 t{me.pos.x + std::sin(a) * r, me.pos.y + (ring == 0 ? 0.2f : 1.0f), me.pos.z + std::cos(a) * r};
            facing::Face(t);
            for (int w = 0; w < 40 && facing::Busy() && !prompts::AnyVisible(); ++w) Sleep(50);
            for (int w = 0; w < 12 && !prompts::AnyVisible(); ++w) Sleep(50);  // drawn a moment after it comes into view
        }
    if (prompts::AnyVisible()) return true;
    // The reconstruction camera is an orbit with yaw / pitch limits, not the gameplay camera: the world-point turns
    // above push one way into a limit and never try the other side (02C, 2026-12-01: "VINIERON DE LA COCINA" showed
    // only with the view turned left and down; every ring point asked for a right turn). Scan the camera itself:
    // left then right at three heights, back to the start, stopping as soon as a prompt is drawn.
    LOG("reconstruct: rings found nothing; scanning the camera");
    auto mouse = [](int dx, int dy) {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dx = dx;
        in.mi.dy = dy;
        in.mi.dwFlags = MOUSEEVENTF_MOVE;
        SendInput(1, &in, sizeof in);
    };
    auto seen = [&] {
        for (int w = 0; w < 6; ++w) {
            if (prompts::AnyVisible()) return true;
            Sleep(50);
        }
        return prompts::AnyVisible();
    };
    const int kStep = 120, kSteps = 18;  // ~5 degrees a step (24 counts per degree), ~90 degrees each way
    for (int dyLevel : {0, 160, 160, -480}) {  // level, lower, lower still, then up above the start
        if (g_job != job || !Active()) return false;
        if (dyLevel) {
            mouse(0, dyLevel);
            if (seen()) return true;
        }
        for (int dir : {-1, 1}) {
            for (int k = 0; k < kSteps; ++k) {
                if (g_job != job || !Active() || !input::GameInFront()) return false;
                mouse(dir * kStep, 0);
                if (seen()) {
                    LOG("reconstruct: prompt drawn after a camera scan step (%d, level %d)", dir * (k + 1), dyLevel);
                    return true;
                }
            }
            mouse(-dir * kStep * kSteps, 0);  // back to the middle before the other side
            Sleep(150);
        }
    }
    mouse(0, 160);  // the starting height again
    return prompts::AnyVisible();
}

bool Missing() {
    std::lock_guard lk(g_mu);
    return g_missing;
}

void RunTracking(int job) {
    {
        std::lock_guard lk(g_mu);
        if (g_found) {
            speech::Say(text::Mod("tracking_found"));
            return;
        }
        if (g_missing) {
            speech::Say(text::Mod("tracking_missing"));
            return;
        }
        LOG("reconstruct: tracking from %.3f", g_progress);
    }
    // Enter plays the memory to where the suspect is seen; the player marks her with the next Enter (the mod finds
    // what a sighted player sees, the player acts: 2026-11-30).
    const bool scrubbed = !prompts::AnyVisible();
    if (scrubbed) HoldUntilPrompt(job, "D");
    if (Missing()) return;  // the game says so itself
    if (g_job == job && !prompts::AnyVisible() && Active()) {  // scrubbed past it earlier: look back
        LOG("reconstruct: no prompt up to the end; going back");
        HoldUntilPrompt(job, "A");
    }
    if (g_job != job) return;
    {
        std::lock_guard lk(g_mu);
        LOG("reconstruct: timeline at %.3f, prompt %d", g_progress, prompts::AnyVisible());
    }
    if (prompts::AnyVisible()) {
        if (scrubbed) speech::SayEvent(text::Mod("tracking_spotted"));
        else prompts::PerformCurrent();
    } else if (Active()) speech::Say(text::Mod("tracking_none"));
}

void Run(int job) {
    bool tracking;
    {
        std::lock_guard lk(g_mu);
        tracking = g_tracking;
    }
    if (tracking) {
        RunTracking(job);
        return;
    }
    float start = 0, end = 0, now = 0;
    int id = -1;
    {
        std::lock_guard lk(g_mu);
        for (auto& [i, h] : g_events)
            if (h.state != "found") {
                id = i, start = h.start, end = h.start + h.duration;
                break;
            }
        now = g_progress;
    }
    if (id < 0) {
        speech::Say(text::Mod("reconstruct_none"));
        return;
    }
    auto inside = [start, end] {  // by value: the gesture thread may call it after Run returns
        std::lock_guard lk(g_mu);
        float margin = (end - start) * 0.2f;
        return g_progress >= start + margin && g_progress <= end - margin;
    };
    bool moved = !inside();  // played to the event: the player analyses it with the next Enter
    if (moved) {
        std::string key = now < start ? "D" : "A";
        LOG("reconstruct: event %d (%.3f..%.3f), timeline at %.3f: holding %s", id, start, end, now, key.c_str());
        gesture::Spec g;
        g.kind = gesture::kKey;
        g.behavior = gesture::kHold;
        g.key = key;
        g.maxHoldMs = 15000;
        g.finished = [job, inside] { return g_job != job || inside() || prompts::AnyVisible() || !Active(); };
        gesture::Perform(g);
        DWORD t0 = GetTickCount();
        while (g_job == job && !inside() && !prompts::AnyVisible() && Active() && GetTickCount() - t0 < 15000)
            Sleep(30);
    }
    Sleep(700);  // the event's prompt is drawn a moment after the timeline stops in its span
    if (g_job != job) return;
    if (!prompts::AnyVisible() && Active() && inside()) {
        if (SweepForPrompt(job)) moved = true;  // found by turning: the next Enter analyses it
    }
    if (g_job != job) return;
    {
        std::lock_guard lk(g_mu);
        LOG("reconstruct: timeline at %.3f, prompt %d", g_progress, prompts::AnyVisible());
    }
    if (prompts::AnyVisible()) {
        if (moved) speech::SayEvent(text::Mod("reconstruct_ready"));
        else prompts::PerformCurrent();
    }
}

}  // namespace

void Init() { as3::On("DBHA_trace", OnTrace); }

bool Active() {
    std::lock_guard lk(g_mu);
    return ActiveLocked();
}

void Enter() {
    if (g_busy.exchange(true)) return;
    int job = ++g_job;
    std::thread([job] {
        Run(job);
        g_busy = false;
    }).detach();
}

void Leave() {
    ++g_job;
    bool locked;
    {
        std::lock_guard lk(g_mu);
        locked = !g_tracking && !g_exitShown;
    }
    if (locked) speech::Say(text::Mod("reconstruct_not_done"));  // still tried: the game decides
    LOG("reconstruct: leaving (Tab)%s", locked ? ", exit not shown yet" : "");
    gesture::Spec g;
    g.kind = gesture::kKey;
    g.behavior = gesture::kHold;  // a tap did not close it (06CB, 2026-11-29): held until the view is gone, max 2 s
    g.key = "Tab";
    g.scan = 0x0F;  // DIK_TAB: the label lookup knows only the game's localized key names
    g.maxHoldMs = 2000;
    g.finished = [] { return !Active(); };
    gesture::Perform(g);
}

}  // namespace dbha::reconstruct
