// Connor's crime-scene analysis mode: the engine drives MP_ANALYSE_RETICLE with QDF_update({reticleX, reticleY,
// targetCount, target<i>ID, target<i>X, target<i>Y, target<i>Distance, target<i>State}) every frame and
// MP_ANALYZEHUD_2D with the clue counter (verified 2026-11-25, Hostage). A sighted player turns the camera until a
// clue is under the centre reticle and holds the left button. The assist does that: aim at the nearest clue not yet
// analysed, then hold the left button.
#include "features/analysis.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <mutex>
#include <thread>
#include <vector>

#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "game/as3bridge.h"
#include "game/gfx.h"
#include "game/uiframe.h"
#include "game/world.h"
#include "game/selection.h"
#include "core/audio.h"
#include "core/text.h"
#include "features/scanner.h"
#include "features/facing.h"
#include "features/prompts.h"
#include "features/preconstruct.h"
#include "features/reconstruct.h"
#include <functional>

namespace dbha::analysis {
namespace {

struct Target {
    int id;
    float x, y, dist;
    int state;
};

std::mutex g_mu;
float g_rx = 0, g_ry = 0;
std::vector<Target> g_targets;
DWORD g_lastUpdate = 0;
bool g_announced = false;
std::atomic<int> g_job{0};

// ---- Marker view (Kara's quick-thinking view in a fight, 02K, 2026-11-27): time stops, MP_ANALYSE_RETICLE shows
// without target data and GLOBAL_MARKER_01 markers float on things; a planned move ("PROTEGER, D") is offered only
// while the reticle sits on its marker. The mouse turns the camera within limits (2026-11-28: a large move up-left
// stops at the view's top-left corner). The assist pushes the camera into that corner and sweeps from it, so every
// position is an offset from a fixed reference (offsets from the start drifted once the camera hit a limit), then
// returns to each found move the same way.
std::atomic<bool> g_reticleShown{false};
// While the reticle sits on a marker the game hides the reticle and every marker and shows that move's prompt;
// leaving it re-inits them (2026-11-28). So hides / inits within a view are not its end.
std::set<void*> g_markers;  // marker movies seen in this view (g_mu)
bool g_session = false;     // a marker view is running (g_mu)
DWORD g_reticleHiddenAt = 0;
// The reticle movie of the current view: destroyed without QDF_hide when the game moves on (03M: Markus' diagnosis
// reticle vanished into the crawl, and Enter kept sweeping for Kara's markers). (g_mu)
void* g_reticleMovie = nullptr;
uint32_t g_reticleGen = 0;
// Updates arrive every frame (Connor / Markus analysis), not once (Kara's marker view): never a marker view. (g_mu)
bool g_liveView = false;
bool ReticleAliveLocked() {
    return g_reticleShown && g_reticleMovie && uiframe::Generation(g_reticleMovie) == g_reticleGen;
}
std::atomic<DWORD> g_onMarkerAt{0};
struct Found {
    std::string key, spoken;
    int x, y;  // camera offset in mouse counts from the view's top-left corner
};
std::vector<Found> g_found;  // g_mu
int g_curX = 0, g_curY = 0, g_foundIdx = -1;
std::atomic<int> g_markerJob{0};
std::atomic<bool> g_markerBusy{false};
DWORD g_roundAt = 0;      // a new round (view) started (g_mu)
bool g_viewSaid = false;  // "marker_view" said this round (g_mu)

std::atomic<int> g_clueTotal{0}, g_clueFound{0};
// MP_ANALYZEHUD_2D.QDF_OnInitialize {bHideReconstruct}: false when the view offers "RECONSTRUIR" once every clue is
// analysed (06CB victim).
std::atomic<bool> g_hideRecon{true};
std::atomic<DWORD> g_thoughtAt{0};  // a thought (not the view's own instructions) was shown

void OnTrace(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 2) return;
    std::string tag = gfx::ToString(a[1]);
    DWORD now = GetTickCount();
    if (tag == "MP_ANALYSE_RETICLE.QDF_init") {
        std::lock_guard lk(g_mu);
        g_reticleShown = true;
        g_reticleMovie = movie;
        g_reticleGen = uiframe::Generation(movie);
        // Back from a marker: the same view. A new round once a move was made (a prompt won: the camera and the
        // moves differ) or after a long pause without the view.
        DWORD win = prompts::LastWinTick();
        bool won = win && win - g_roundAt < 0x80000000u && win != g_roundAt;
        if (!g_session || (!g_markerBusy && (won || now - g_reticleHiddenAt > 30000))) {
            g_found.clear();
            g_curX = g_curY = 0;
            g_foundIdx = -1;
            g_viewSaid = false;
            g_roundAt = now;
            g_liveView = false;
            ++g_markerJob;
        }
        g_session = true;
    } else if (tag == "MP_ANALYSE_RETICLE.QDF_hide" || tag == "MP_ANALYSE_RETICLE.QDF_OnRelease") {
        std::lock_guard lk(g_mu);
        g_reticleShown = false;
        g_reticleHiddenAt = now;
        g_onMarkerAt = now;
    } else if (tag.rfind("GLOBAL_MARKER_01.", 0) == 0) {
        std::lock_guard lk(g_mu);
        if (!g_reticleShown && now - g_reticleHiddenAt > 10000) {  // a view long gone: forget its markers
            g_markers.clear();
            g_session = false;
        }
        g_markers.insert(movie);
    }
    if (n < 3) return;
    // The symbol-search HUD's counter ("2 de 3"): a symbol can be left with no locator registered (05M Qr Code 04:
    // the third is behind a plank; looking at its spot shows "SÍMBOLO OCULTO" and unlocks the way under the fence).
    if (tag == "MP_ANALYZEHUD_2D.QDF_OnInitialize" && gfx::IsObject(a[2])) {
        g_hideRecon = gfx::GetBool(a[2], "bHideReconstruct", true);
        g_clueTotal = 0;
        g_clueFound = 0;
    } else if (tag == "MP_ANALYZEHUD_2D.QDF_setText" && gfx::IsObject(a[2])) {
        g_clueTotal = int(gfx::GetNumber(a[2], "iTotalClue", 0));
        g_clueFound = int(gfx::GetNumber(a[2], "iCurrentClue", 0));
    } else if (tag == "MP_ANALYZEHUD_2D.QDF_updateCounter" && gfx::IsObject(a[2])) {
        // The HUD counts up ("1 de 3") as each symbol is analysed: say it (only the view's opening was said).
        int found = int(gfx::GetNumber(a[2], "iNumberFind", 0)), was = g_clueFound.exchange(found);
        if (found > was && g_clueTotal > 0) speech::SayEvent(text::NofM(found, g_clueTotal));
    }
    if (tag == "MP_ANALYSE_RETICLE.QDF_update" && gfx::IsObject(a[2])) {
        const gfx::Value& d = a[2];
        std::vector<Target> t;
        int count = int(gfx::GetNumber(d, "targetCount", 0));
        for (int i = 0; i < count && i < 32; ++i) {
            char k[32];
            Target x{};
            snprintf(k, sizeof k, "target%dID", i);
            x.id = int(gfx::GetNumber(d, k, 0));
            snprintf(k, sizeof k, "target%dX", i);
            x.x = float(gfx::GetNumber(d, k, 0));
            snprintf(k, sizeof k, "target%dY", i);
            x.y = float(gfx::GetNumber(d, k, 0));
            snprintf(k, sizeof k, "target%dDistance", i);
            x.dist = float(gfx::GetNumber(d, k, 0));
            snprintf(k, sizeof k, "target%dState", i);
            x.state = int(gfx::GetNumber(d, k, 0));
            t.push_back(x);
        }
        std::lock_guard lk(g_mu);
        g_rx = float(gfx::GetNumber(d, "reticleX", 0));
        g_ry = float(gfx::GetNumber(d, "reticleY", 0));
        // Discovery: reticle state changes. (05M graffiti symbol search, 2026-11-28: targetCount 0, reticleX/Y and
        // state stay 0.07,-0.09 / 0 while the reticle moves on screen: the symbol test is not in this movie.)
        static int lastState = -1;
        int rstate = int(gfx::GetNumber(d, "reticleState", 0));
        if (rstate != lastState) {
            LOG("analysis: reticle state %d at %.2f,%.2f", rstate, g_rx, g_ry);
            lastState = rstate;
        }
        bool fresh = GetTickCount() - g_lastUpdate > 3000;
        if (GetTickCount() - g_lastUpdate < 300) g_liveView = true;
        g_lastUpdate = GetTickCount();
        // Log the first updates of a session, then whenever a target's state changes (learning what states mean).
        static int logs = 0;
        static std::string lastStates;
        std::string states;
        for (auto& x : t) states += std::to_string(x.id) + ":" + std::to_string(x.state) + " ";
        if (fresh) logs = 0;
        bool changed = states != lastStates;
        lastStates = states;
        if (logs++ < 3 || changed) {
            std::string s;
            for (auto& x : t) {
                char b[96];
                snprintf(b, sizeof b, " [%d %.2f,%.2f d%.2f s%d]", x.id, x.x, x.y, x.dist, x.state);
                s += b;
            }
            LOG("analysis: reticle %.2f,%.2f%s", g_rx, g_ry, s.c_str());
        }
        if (fresh) g_announced = false;
        // Markus' decision view (06MB "spare or kill the guard", 2026-11-29) sends an update without targets, shows
        // GLOBAL_MARKER_01 markers and runs a 25 s timer: it was never announced.
        if (!g_announced && (!t.empty() || (fresh && g_reticleShown))) {
            g_announced = true;
            // Connor's analysis updates every frame; Kara's quick-thinking view sends one update at its start and
            // shows markers instead (02K): tell them apart a moment later.
            size_t count = t.size();
            std::thread([count] {
                Sleep(700);
                bool live, markers;
                {
                    std::lock_guard lk(g_mu);
                    live = GetTickCount() - g_lastUpdate < 500;
                    markers = !g_markers.empty();
                }
                if (preconstruct::Active()) return;  // routes: features/preconstruct says the view
                if (live && count) speech::SayEvent(text::Plural("analysis_start", count));
                else if (!live && markers && g_reticleShown && !g_markerBusy) {
                    {
                        std::lock_guard lk(g_mu);
                        if (g_viewSaid) return;
                        g_viewSaid = true;
                    }
                    speech::SayEvent(text::Mod(count ? "marker_view" : "marker_choice"));
                }
            }).detach();
        }
        g_targets = std::move(t);
    }
}

// Names of the reticle's targets: the engine's "ScanTarget<Name>" points (Connor's face scan, 02C) come in the same
// order and at the same distances from the camera (2026-11-27); matched by camera distance, nearest first.
struct Named {
    std::string name;
    world::Vec3 pos;  // the scan point (a face) in the world
};
std::map<int, Named> TargetNames(const std::vector<Target>& ts) {
    std::map<int, Named> out;
    world::Pose cam;
    if (!world::CameraPose(cam)) return out;
    struct Spot {
        std::string name;
        float dist;
        world::Vec3 pos;
        bool used = false;
    };
    std::vector<Spot> spots;
    for (auto& a : world::Interactions())
        if (a.name.rfind("ScanTarget", 0) == 0 && a.name.size() > 10)
            spots.push_back({text::DevName(a.name.substr(10)),
                             std::sqrt((a.pos.x - cam.pos.x) * (a.pos.x - cam.pos.x) +
                                       (a.pos.y - cam.pos.y) * (a.pos.y - cam.pos.y) +
                                       (a.pos.z - cam.pos.z) * (a.pos.z - cam.pos.z)),
                             a.pos});
    for (auto& t : ts) {
        Spot* best = nullptr;
        for (auto& sp : spots)
            if (!sp.used && std::fabs(sp.dist - t.dist) < 0.6f &&
                (!best || std::fabs(sp.dist - t.dist) < std::fabs(best->dist - t.dist)))
                best = &sp;
        if (best) {
            best->used = true;
            out[t.id] = {best->name, best->pos};
        }
    }
    return out;
}

bool Snapshot(float& rx, float& ry, std::vector<Target>& t) {
    std::lock_guard lk(g_mu);
    if (GetTickCount() - g_lastUpdate > 1000) return false;
    rx = g_rx;
    ry = g_ry;
    t = g_targets;
    return true;
}

void Mouse(int dx, int dy, DWORD flags = MOUSEEVENTF_MOVE) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = flags;
    SendInput(1, &in, sizeof in);
}

// targetState: 1 = on screen, -1 = off screen (bar face scan, 2026-11-27); what an analysed target reports is not
// known yet, so the assist remembers what it analysed (ids are per level; entries expire after 10 minutes).
std::map<int, DWORD> g_done;
int g_aimed = 0;  // the clue the last Enter brought under the reticle (0: none); the next Enter analyses it
bool Done(int id) {
    auto it = g_done.find(id);
    return it != g_done.end() && GetTickCount() - it->second < 600000;
}

// Face scan (Connor, 02C): the scan view lasts only while the right button is held ("hold R2 to activate face scan").
struct ScanHold {
    bool on;
    explicit ScanHold(bool h) : on(h) {
        if (on) Mouse(0, 0, MOUSEEVENTF_RIGHTDOWN);
    }
    ~ScanHold() {
        if (on) Mouse(0, 0, MOUSEEVENTF_RIGHTUP);
    }
};

bool AimSelection(int job);

void KeyF(bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = 0x21;  // F, the game's reconstruct key (not one the mod keeps)
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP);
    SendInput(1, &in, sizeof in);
}

// Every clue analysed and the view offers "RECONSTRUIR. F": the game opens the reconstruction while F is held ~1.5 s,
// and not while the reticle sits on a clue (its hold prompt is drawn) (06CB victim, sessions 17 and 20). Enter there
// is the player choosing that action; without it Enter re-held an analysed clue's close-up (2026-11-30).
bool OpenReconstruction(int job) {
    for (int attempt = 1; attempt <= 2 && g_job == job; ++attempt) {
        for (int i = 0; i < 12 && prompts::AnyVisible() && g_job == job; ++i) {  // off the clue
            Mouse(120, 0);
            Sleep(120);
        }
        LOG("analysis: every clue analysed; holding F to reconstruct (attempt %d, prompt drawn %d)", attempt,
            prompts::AnyVisible());
        KeyF(true);
        for (int i = 0; i < 60 && !reconstruct::Active() && g_job == job; ++i) Sleep(50);
        KeyF(false);
        for (int i = 0; i < 20 && !reconstruct::Active(); ++i) Sleep(50);
        if (reconstruct::Active()) return true;
    }
    LOG("analysis: the reconstruction did not open");
    return false;
}

void Run(int job, bool holdScan) {
    ScanHold scan(holdScan);
    float rx, ry;
    std::vector<Target> ts;
    for (int i = 0; i < 40 && !Snapshot(rx, ry, ts); ++i) Sleep(50);  // the reticle appears after the button
    if (Snapshot(rx, ry, ts) && ts.empty() && AimSelection(job)) return;  // a screen-selection view (05M)
    if (!Snapshot(rx, ry, ts)) {
        // No analysis view (Kara's scan is the same prompt, 01KB): just keep holding a little, like a hold prompt.
        LOG("analysis: no reticle");
        if (holdScan) Sleep(2500);
        return;
    }
    // The person selected in the scanner when a target carries that name; else the pending target nearest the
    // reticle (the player faces the person or clue first).
    int pick = -1;
    float best = 1e9f;
    auto names = TargetNames(ts);
    std::string want = scanner::SelectedName();
    for (size_t i = 0; i < ts.size(); ++i) {
        auto n = names.find(ts[i].id);
        if (!want.empty() && n != names.end() && n->second.name == want) {
            pick = int(i);
            LOG("analysis: selected person '%s' is target %d", want.c_str(), ts[i].id);
            break;
        }
        if (Done(ts[i].id)) continue;
        float d = std::hypot(ts[i].x - rx, ts[i].y - ry) + (ts[i].state == 1 ? 0.0f : 10.0f);  // on screen first
        if (d < best) {
            best = d;
            pick = int(i);
        }
    }
    if (pick < 0) {
        // Every scan target done, but the view goes on with clue spots on the body (06CB victim, 2026-11-29: face,
        // heart and neck locators after the three scans; Enter said "no clue left" while "hold to analyse" was drawn).
        if (!holdScan && !g_hideRecon && g_clueTotal > 0 && g_clueFound >= g_clueTotal && OpenReconstruction(job))
            return;
        if (AimSelection(job)) return;
        speech::Say(text::Mod("analysis_none"));
        return;
    }
    // The second Enter analyses the clue the first one aimed at, even if the view drifted off it meanwhile (06CB
    // victim, 2026-11-30: 0.16 off by then, and the nearest-clue rule picked another one).
    bool again = false;
    if (!holdScan && g_aimed)
        for (size_t i = 0; i < ts.size(); ++i)
            if (ts[i].id == g_aimed && !Done(g_aimed)) pick = int(i), again = true;
    g_aimed = 0;
    int id = ts[pick].id;
    auto nm = names.find(id);
    // In an analysis view Enter brings the next clue under the reticle and names it; the player analyses it with the
    // next Enter (2026-11-30: the mod finds what a sighted player sees, the player acts). Connor's face scan
    // (holdScan) is one action: its view lasts only while the button is held, on the person the player chose.
    const float err0 = std::hypot(ts[pick].x - rx, ts[pick].y - ry);
    const bool onReticle = (again || err0 < 0.07f) && !Done(id);
    if (!holdScan && onReticle) LOG("analysis: %d already under the reticle: analysing", id);
    else LOG("analysis: aiming at %d (%s)", id, nm != names.end() ? nm->second.name.c_str() : "?");
    if (nm != names.end() && !(!holdScan && onReticle)) {
        speech::Say(nm->second.name);
        // Turn the camera at the scan point in the world first (closed loop, verified): close targets swing across
        // the screen with small mouse moves, so the reticle loop alone oscillates (Hank at 1.3 m, 2026-11-27).
        facing::Face(nm->second.pos);
        Sleep(100);
        for (int i = 0; i < 60 && facing::Busy() && g_job == job; ++i) Sleep(50);
    }
    // Then centre it on the reticle: screen x right / y up; mouse right turns right, mouse up looks up.
    bool centred = !holdScan && onReticle && err0 < 0.07f;  // aimed before but drifted: re-centred quietly
    int sweep = 0;  // while the target is off screen: the side it was first seen on (keeps turning that way)
    for (int i = 0; i < 60 && g_job == job && !centred; ++i) {
        if (!Snapshot(rx, ry, ts)) return;
        const Target* t = nullptr;
        for (auto& x : ts)
            if (x.id == id) t = &x;
        if (!t) return;
        float ex = t->x - rx, ey = t->y - ry;
        float err = std::hypot(ex, ey);
        if (err < 0.07f) {  // positions jitter by a few hundredths frame to frame
            centred = true;
            break;
        }
        // Off-screen targets are clamped to the screen edge (+-1): the error no longer says how far, and Markus'
        // diagnosis view (03M) needs ~800 counts to bring the legs in. Big steps there, fine steps on screen.
        bool edge = std::fabs(t->x) > 0.97f || std::fabs(t->y) > 0.97f;
        float lim = edge ? 200.0f : 40.0f;
        int dx = int(std::lround(std::clamp(ex * 120.0f, -lim, lim)));
        int dy = int(std::lround(std::clamp(-ey * 120.0f, -lim, lim)));
        // A target behind the view can project onto the other edge as the view turns, and the loop then turns back
        // and forth (06C Hank's heart, 2026-11-29: clamped at the right edge; 60 steps without bringing it in, while
        // ~2100 counts right brought it on screen). Off screen, keep turning toward the side it was first seen on.
        if (edge && std::fabs(t->x) > 0.97f) {
            if (!sweep) sweep = t->x > 0 ? 1 : -1;
            dx = sweep * 200;
        } else if (!edge) {
            sweep = 0;
        }
        if (i % 10 == 0)
            LOG("analysis: aim step %d target (%.2f, %.2f) reticle (%.2f, %.2f) mouse %d,%d", i, t->x, t->y, rx, ry, dx, dy);
        Mouse(dx, dy);
        Sleep(90);
    }
    if (!centred) {
        // Not marked done: the next Enter tries it again.
        LOG("analysis: could not bring %d under the reticle", id);
        speech::Say(text::Mod("analysis_unreachable"));
        return;
    }
    if (!holdScan && !onReticle) {
        g_aimed = id;
        speech::Say(text::Mod("analysis_ready"));
        return;
    }
    // Hold the left button until the target's state changes from on screen (analysed: HYPOTHESIS) or 4 s.
    Mouse(0, 0, MOUSEEVENTF_LEFTDOWN);
    int last = 1;
    for (int i = 0; i < 80 && g_job == job; ++i) {
        Sleep(50);
        if (!Snapshot(rx, ry, ts)) break;
        bool changed = false;
        for (auto& x : ts)
            if (x.id == id) {
                if (x.state > 1) changed = true;  // 0 shows up while it sits under the reticle (2026-11-27)
                last = x.state;
            }
        if (changed) break;
    }
    Mouse(0, 0, MOUSEEVENTF_LEFTUP);
    g_done[id] = GetTickCount();
    LOG("analysis: hold released for %d (state %d)", id, last);
    if (holdScan) Sleep(1500);  // keep the scan view while the result shows
}


// ---- Screen-selection views (05M graffiti symbol search, 2026-11-28): the engine's SCREEN_SELECTION_CONTROLLER
// gives each registered locator's screen position and its distance to the reticle (game/selection.h); the game
// offers the action ("PULSA EL BOTÓN IZQUIERDO DEL RATÓN PARA ANALIZAR EL SÍMBOLO") once the reticle stays within
// SelectionRadius for SelectionDelay. The assist brings the locator on screen (square spiral of camera turns),
// centres it on the reticle (closed loop with a measured mouse gain), waits for the prompt and performs it.
std::map<std::string, DWORD> g_selDone;
bool SelDone(const std::string& n) {
    auto it = g_selDone.find(n);
    return it != g_selDone.end() && GetTickCount() - it->second < 600000;
}

bool SelFind(selection::Snapshot& s, const std::string& want, selection::Target& out) {
    if (!selection::Get(s)) return false;
    for (auto& t : s.targets)
        if (t.name == want) {
            out = t;
            return true;
        }
    return false;
}

// Reads the target until its screen position stops changing: the view's camera eases after each mouse move (05M Qr Code
// 02, 2026-11-28: a gain read 150 ms after the edge steps came out 4x too small on x and with the wrong sign on y).
bool Settle(selection::Snapshot& s, const std::string& want, selection::Target& t) {
    float px = 9, py = 9;
    int calm = 0;
    for (DWORD t0 = GetTickCount(); GetTickCount() - t0 < 1000; Sleep(50)) {
        if (!SelFind(s, want, t)) return false;
        if (std::fabs(t.x - px) < 0.004f && std::fabs(t.y - py) < 0.004f) {
            if (++calm >= 2) break;
        } else {
            calm = 0;
        }
        px = t.x;
        py = t.y;
    }
    return true;
}

void WaitAndPerform(const std::string& name, DWORD waitMs) {
    for (DWORD t0 = GetTickCount(); GetTickCount() - t0 < waitMs; Sleep(50))
        if (prompts::AnyVisible()) {
            LOG("selection: prompt shown on '%s', performing it", name.c_str());
            g_selDone[name] = GetTickCount();
            prompts::PerformCurrent();
            return;
        }
    // No interaction prompt: the 05M symbol search says "PULSA EL BOTÓN IZQUIERDO DEL RATÓN PARA ANALIZAR EL SÍMBOLO"
    // as HUD text once the reticle is on the symbol (2026-11-28): the left click analyses it.
    LOG("selection: no prompt on '%s'; left click", name.c_str());
    g_selDone[name] = GetTickCount();
    Mouse(0, 0, MOUSEEVENTF_LEFTDOWN);
    Sleep(80);
    Mouse(0, 0, MOUSEEVENTF_LEFTUP);
}

// Brings a registered locator of the selection view onto the reticle (within half the selection radius).
// 1 centred, 0 the view closed or the job was replaced, -1 not reachable (said).
int CentreOn(const std::string& want, int job) {
    selection::Snapshot s;
    selection::Target t;
    if (!SelFind(s, want, t)) return 0;
    // 1. On screen: turn the camera in a growing square spiral until the engine projects it inside the screen.
    if (!t.onScreen) {
        speech::Say(text::Mod("select_search"));
        static const int kDx[4] = {1, 0, -1, 0}, kDy[4] = {0, 1, 0, -1};
        const int kStep = 120;
        int leg = 1, dir = 0;
        for (int moves = 0; moves < 240 && !t.onScreen && g_job == job;) {
            for (int k = 0; k < leg && !t.onScreen && g_job == job; ++k, ++moves) {
                Mouse(kDx[dir] * kStep, kDy[dir] * kStep);
                Sleep(60);
                if (!SelFind(s, want, t)) return 0;  // the view closed
            }
            dir = (dir + 1) % 4;
            if (dir % 2 == 0) ++leg;
        }
        if (!t.onScreen) {
            LOG("selection: '%s' never came on screen", want.c_str());
            speech::Say(text::Mod("analysis_unreachable"));
            return -1;
        }
    }
    // 1b. A target beyond a screen edge is clamped to it (05M subway graffiti, 2026-11-28: y = -1.000 while the mouse
    // moved down; the error does not respond, so no gain can be measured). Step the camera along each pinned axis,
    // one way and then the other, until the value leaves the edge.
    auto pinned = [](float v) { return std::fabs(v) >= 0.995f; };
    auto lost = [&] { return !t.onScreen || pinned(t.x) || pinned(t.y); };
    // false: the view closed or the target cannot be brought off the edge.
    auto freeEdges = [&]() -> bool {
        for (int axis = 0; axis < 2 && g_job == job; ++axis) {
            auto val = [&] { return axis == 0 ? t.x : t.y; };
            if (!pinned(val())) continue;
            bool freed = false;
            for (int dir : {1, -1}) {
                for (int k = 0; k < (dir == 1 ? 8 : 16) && !freed && g_job == job; ++k) {
                    Mouse(axis == 0 ? dir * 120 : 0, axis == 1 ? dir * 120 : 0);
                    Sleep(90);
                    if (!SelFind(s, want, t)) return false;
                    freed = !pinned(val());
                }
                if (freed) break;
            }
            LOG("selection: axis %d %s the edge (now %.3f,%.3f)", axis, freed ? "left" : "stuck at", t.x, t.y);
            if (!freed) return false;
        }
        return Settle(s, want, t);
    };
    // 2. Measure how the error responds to the mouse, one axis at a time (units and signs are the view's own; moving
    // both at once near an edge mixed the axes up), from settled readings only.
    const int kProbe = 40;
    float kx = 0, ky = 0;
    auto measure = [&]() -> bool {
        for (int axis = 0; axis < 2; ++axis) {
            float& k = axis == 0 ? kx : ky;
            k = 0;
            for (int dir : {1, -1}) {
                if (!Settle(s, want, t)) return false;
                if (lost() && !freeEdges()) return false;
                float before = axis == 0 ? t.x : t.y;
                Mouse(axis == 0 ? dir * kProbe : 0, axis == 1 ? dir * kProbe : 0);
                Sleep(60);
                if (!Settle(s, want, t)) return false;
                if (lost()) continue;  // pushed it over an edge: the other way
                k = ((axis == 0 ? t.x : t.y) - before) / (dir * kProbe);
                break;
            }
        }
        LOG("selection: gain %.5f, %.5f per count (at %.3f,%.3f)", kx, ky, t.x, t.y);
        return std::fabs(kx) >= 1e-5f && std::fabs(ky) >= 1e-5f;
    };
    bool centred = false;
    int recoveries = 0;
    if (!Settle(s, want, t)) return 0;
    bool ok = (!lost() || freeEdges()) && measure();
    for (int i = 0; ok && i < 40 && g_job == job; ++i) {
        if (!Settle(s, want, t)) return 0;
        if (lost()) {
            // Overshot off the screen: free it again and re-measure (the gain changes across the view).
            LOG("selection: lost '%s' at %.3f,%.3f; recovering", want.c_str(), t.x, t.y);
            ok = ++recoveries <= 3 && freeEdges() && measure();
            continue;
        }
        float ex = t.x - s.rx, ey = t.y - s.ry;
        if (t.dist < s.radius * 0.5f) {
            centred = true;
            break;
        }
        int dx = int(std::lround(std::clamp(-ex / kx * 0.6f, -120.0f, 120.0f)));
        int dy = int(std::lround(std::clamp(-ey / ky * 0.6f, -120.0f, 120.0f)));
        if (!dx && !dy) dx = ex * kx < 0 ? 1 : -1;
        Mouse(dx, dy);
        Sleep(70);
    }
    if (!SelFind(s, want, t)) return 0;  // the view closed
    LOG("selection: '%s' %s (dist %.3g)", want.c_str(), centred ? "centred" : "not centred", t.dist);
    if (!centred) {
        if (g_job != job) return 0;  // replaced (another Tab): not a failure
        speech::Say(text::Mod("analysis_unreachable"));
        return -1;
    }
    return 1;
}

// True when a selection view handled Enter.
bool HiddenSweep(int job);

bool AimSelection(int job) {
    selection::Snapshot s;
    if (!selection::Get(s)) return false;
    bool pending = false;
    for (auto& t : s.targets) pending |= !SelDone(t.name);
    if (!pending && g_clueTotal > g_clueFound) return HiddenSweep(job);
    if (s.targets.empty()) return false;
    // Already on a target with its prompt drawn: perform it.
    for (auto& t : s.targets)
        if (t.onScreen && t.dist < s.radius && prompts::AnyVisible()) {
            WaitAndPerform(t.name, 100);
            return true;
        }
    const selection::Target* pick = nullptr;
    for (auto& t : s.targets) {
        if (SelDone(t.name)) continue;
        if (!pick || (t.onScreen && (!pick->onScreen || t.dist < pick->dist))) pick = &t;
    }
    if (!pick) {
        speech::Say(text::Mod("analysis_none"));
        return true;
    }
    const std::string want = pick->name;
    // Already under the reticle (the last Enter aimed at it): the player analyses it now.
    if (pick->onScreen && pick->dist < s.radius) {
        WaitAndPerform(want, DWORD(std::max(0.0f, s.delay) * 1000) + 1500);
        return true;
    }
    LOG("selection: aiming at '%s' (%s, dist %.3g, radius %.3f, delay %.2f)", want.c_str(), pick->onScreen ? "on" : "off",
        pick->dist, s.radius, s.delay);
    if (CentreOn(want, job) == 1) speech::Say(text::Mod("analysis_ready"));  // the next Enter analyses it
    return true;
}

// A symbol the view counts but has no locator for (hidden behind something): look the view around in a serpentine
// grid, as a sighted player scans the wall, until the game shows a thought about it ("SÍMBOLO OCULTO"), the counter
// moves or the view closes; then let the view go. 05M Qr Code 04, 2026-11-28 (found by a 150 px grid sweep).
bool HiddenSweep(int job) {
    LOG("selection: %d of %d symbols, none registered: sweeping for a hidden one", int(g_clueFound), int(g_clueTotal));
    speech::Say(text::Mod("select_sweep"));
    const DWORD t0 = GetTickCount();
    const int found0 = g_clueFound, kStep = 150, kCols = 11, kRows = 7;
    auto stop = [&] {
        selection::Snapshot s;
        DWORD th = g_thoughtAt;
        return g_job != job || !selection::Get(s) || (th && LONG(th - t0) >= 0) || g_clueFound != found0;
    };
    auto move = [&](int dx, int dy, int steps) {
        for (int i = 0; i < steps && !stop(); ++i) {
            Mouse(dx / steps, dy / steps);
            Sleep(15);
        }
    };
    move(-kStep * (kCols / 2), -kStep * (kRows / 2), 24);
    for (int r = 0; r < kRows && !stop(); ++r) {
        for (int c = 0; c < kCols && !stop(); ++c) {
            Sleep(280);
            if (c < kCols - 1) move(r % 2 == 0 ? kStep : -kStep, 0, 6);
        }
        move(0, kStep, 6);
    }
    DWORD th = g_thoughtAt;
    bool hit = th && LONG(th - t0) >= 0, more = g_clueFound != found0;
    LOG("selection: hidden sweep ended (%s)", hit ? "thought shown" : more ? "counter moved" : g_job != job ? "cancelled" :
                                                  "nothing found");
    if (hit || more) {
        Sleep(1500);  // let the thought be read with the view still up
        if (g_job == job) RequestLeave();
    } else if (g_job == job) {
        // 05M Qr Code 05: the last symbol shows only from the roof.
        speech::Say(text::Mod("select_sweep_none"));
    }
    return true;
}

DWORD g_selSeenAt = 0;
bool g_selSaid = false;

// Moves the camera to an offset (mouse counts from the corner), in small steps (large single moves are clamped).
void MoveTo(int x, int y, int job) {
    while ((g_curX != x || g_curY != y) && g_markerJob == job) {
        int dx = std::clamp(x - g_curX, -120, 120), dy = std::clamp(y - g_curY, -120, 120);
        Mouse(dx, dy);
        g_curX += dx;
        g_curY += dy;
        Sleep(12);
    }
}

// Pushes the camera into the view's top-left limit: the reference of every offset.
void ToCorner(int job) {
    for (int i = 0; i < 40 && g_markerJob == job; ++i) {
        Mouse(-150, -150);
        Sleep(8);
    }
    g_curX = g_curY = 0;
}

void GoTo(int x, int y, int job) {
    ToCorner(job);
    MoveTo(x, y, job);
}

// On a marker the game hides the reticle and shows the move's prompt; its label is typed out over ~0.5 s.
// Records the drawn moves once read (waits up to 1.5 s).
void Record(int job) {
    auto acts = prompts::VisibleActions();
    if (acts.empty()) return;
    for (int w = 0; w < 30 && g_markerJob == job; ++w) {
        bool all = true;
        for (auto& a : acts) all = all && !a.second.empty();
        if (all) break;
        Sleep(50);
        acts = prompts::VisibleActions();
    }
    for (auto& [key, spoken] : acts) {
        std::lock_guard lk(g_mu);
        bool known = false;
        for (auto& f : g_found)
            if (f.key == key) known = true;
        if (!known && g_markerJob == job) {
            g_found.push_back({key, spoken, g_curX, g_curY});
            LOG("markers: '%s' (%s) at %d,%d", spoken.c_str(), key.c_str(), g_curX, g_curY);
        }
    }
}

std::string FoundSpoken(size_t i) {
    std::string key;
    {
        std::lock_guard lk(g_mu);
        if (i >= g_found.size()) return "";
        if (!g_found[i].spoken.empty()) return g_found[i].spoken;
        key = g_found[i].key;
    }
    std::string s = prompts::SpokenFor(key);
    if (s.empty()) return prompts::LabelFor(key);
    std::lock_guard lk(g_mu);
    if (i < g_found.size()) g_found[i].spoken = s;
    return s;
}

void GoToFound(int idx, int job) {
    Found f;
    size_t n;
    {
        std::lock_guard lk(g_mu);
        n = g_found.size();
        if (idx < 0 || size_t(idx) >= n) return;
        f = g_found[idx];
        g_foundIdx = idx;
    }
    GoTo(f.x, f.y, job);
    if (g_markerJob != job) return;
    speech::Say(text::Format("marker_item", FoundSpoken(size_t(idx)), std::to_string(idx + 1), std::to_string(n)));
}

std::string CountText(size_t n) {
    return text::Plural("marker_count", n);
}

// Rows of yaw steps from the corner, until every marker shown has offered its move. Each row starts from the corner
// again (a row running into the right-hand limit would otherwise shift the next one).
void SweepMarkers(int job) {
    g_markerBusy = true;
    speech::Say(text::Mod("marker_search"));
    const int kStepX = 80, kStepY = 140, kWidth = 3600, kHeight = 1680;
    auto allFound = [] {
        std::lock_guard lk(g_mu);
        return !g_markers.empty() && g_found.size() >= g_markers.size();
    };
    for (int y = 0; y <= kHeight && g_markerJob == job && !allFound(); y += kStepY) {
        GoTo(0, y, job);
        world::Pose c0;
        bool cam = world::CameraPose(c0);
        int still = 0;
        for (int x = 0; x <= kWidth && g_markerJob == job; x += kStepX) {
            MoveTo(x, y, job);
            Sleep(45);
            if (GetTickCount() - g_onMarkerAt < 400 || !prompts::VisibleActions().empty()) Record(job);
            if (allFound()) break;
            // The camera stopped turning: the right-hand limit (only if the camera locator follows this view).
            world::Pose c;
            if (cam && world::CameraPose(c)) {
                still = std::fabs(c.fx - c0.fx) + std::fabs(c.fz - c0.fz) < 0.002f ? still + 1 : 0;
                c0 = c;
                if (still >= 6 && x > 600) {
                    LOG("markers: row %d ends at x %d (camera stopped)", y, x);
                    break;
                }
            }
        }
    }
    size_t n;
    {
        std::lock_guard lk(g_mu);
        n = g_found.size();
    }
    LOG("markers: sweep found %zu of %zu", n, g_markers.size());
    if (g_markerJob == job) {
        if (n == 0) {
            speech::Say(text::Mod("marker_none"));
        } else {
            speech::Say(CountText(n));
            GoToFound(0, job);
        }
    }
    g_markerBusy = false;
}

}  // namespace

void Init() { as3::On("DBHA_trace", OnTrace); }

void AimLocator(const std::string& name, std::function<void(int)> done) {
    int job = ++g_job;
    std::thread([name, job, done] {
        LOG("selection: aiming at '%s' (chosen)", name.c_str());
        int r = CentreOn(name, job);
        LOG("selection: aim at '%s' -> %d", name.c_str(), r);
        if (done && g_job == job) done(r);
    }).detach();
}

void CancelAim() { ++g_job; }

bool SelectionView() {
    // Not gated on the reticle movie's updates: they start a few frames after the engine's scan (2026-11-28).
    selection::Snapshot s;
    if (!selection::Get(s)) return false;
    // With no locator left it is still the view while its counter says a symbol remains (hidden ones).
    return !s.targets.empty() || g_clueTotal > g_clueFound;
}

void NoteThought(const std::string& key) {
    // The view's own instructions are not findings.
    for (const char* k : {"DECIPHER", "FIND_THE_SYMBOL", "TRIANGLE_TO_ANALYZE", "TUTO", "DATA_DOWNLOADED"})
        if (key.find(k) != std::string::npos) return;
    g_thoughtAt = GetTickCount();
}

std::atomic<DWORD> g_leaveAt{0};
void RequestLeave() {
    g_leaveAt = GetTickCount();
    ++g_job;  // stops an aim in progress
    LOG("selection: leave requested");
}
bool LeaveRequested(unsigned long since) {
    DWORD at = g_leaveAt;
    return at && LONG(at - DWORD(since)) >= 0;
}

void Tick() {
    if (preconstruct::Active()) return;  // routes, not symbols: features/preconstruct
    selection::Snapshot s;
    // Only hidden symbols left (none registered, or every registered one analysed) for 1.5 s (the counter is updated
    // a moment after the last analysis): say so once per view.
    static DWORD hiddenSince = 0;
    static bool hiddenSaid = false;
    bool onlyHidden = false;
    if (Active() && selection::Get(s) && g_clueTotal > g_clueFound) {
        onlyHidden = true;
        for (auto& t : s.targets) onlyHidden &= SelDone(t.name);
    }
    if (!onlyHidden) hiddenSince = 0;
    else if (!hiddenSince) hiddenSince = GetTickCount();
    if (onlyHidden && s.targets.empty()) {
        g_selSeenAt = GetTickCount();
        if (!g_selSaid) {
            g_selSaid = true;
            g_selDone.clear();
        }
    }
    if (onlyHidden && !hiddenSaid && GetTickCount() - hiddenSince > 1500) {
        hiddenSaid = true;
        speech::SayEvent(text::Mod("select_view_hidden"));
    }
    if (onlyHidden && s.targets.empty()) return;
    if (!Active() || !selection::Get(s) || s.targets.empty()) {
        if (g_selSaid && GetTickCount() - g_selSeenAt > 2000) g_selSaid = false, hiddenSaid = false;
        return;
    }
    g_selSeenAt = GetTickCount();
    // Beacon (rule 21): the pending target nearest the reticle sounds where it is on screen relative to the reticle
    // (left / right; higher pitch above), repeating faster as it gets closer; a bell once it is within the radius.
    const selection::Target* b = nullptr;
    for (auto& t : s.targets)
        if (t.onScreen && !SelDone(t.name) && (!b || t.dist < b->dist)) b = &t;
    static bool onTarget = false;
    if (b) {
        float hw = std::max(0.01f, (s.x1 - s.x0) / 2), hh = std::max(0.01f, (s.y1 - s.y0) / 2);
        float nx = std::clamp((b->x - s.rx) / hw, -1.0f, 1.0f), ny = std::clamp((b->y - s.ry) / hh, -1.0f, 1.0f);
        bool in = b->dist < s.radius;
        if (in && !onTarget) audio::Play("target_on", 0, 1, 0);
        onTarget = in;
        if (!in) {
            float closeness = std::clamp(std::hypot(nx, ny) / 1.4f, 0.0f, 1.0f);
            // Screen y grows downward in this view (HYPOTHESIS until verified): above the reticle = higher pitch.
            audio::Voice("selection", "beacon", nx * 4, 2, -ny * 5, 90 + 700 * closeness, 0.8f);
        }
    } else {
        onTarget = false;
    }
    if (g_selSaid) return;
    g_selSaid = true;
    // A view that opens starts afresh: analysed symbols leave its list, and the next graffiti's symbols reuse the
    // same locator names (05M: "slA3DLocalPart01/02" on Qr Code 02 and 03; remembered, they read "no clues left").
    g_selDone.clear();
    // An analysis view whose clue spots are also selection locators (06CB victim, 2026-11-30) was announced twice:
    // its reticle targets already said "Análisis: N pistas".
    float rx, ry;
    std::vector<Target> ts;
    if (Snapshot(rx, ry, ts) && !ts.empty()) return;
    size_t n = 0;
    for (auto& t : s.targets) n += SelDone(t.name) ? 0 : 1;
    speech::SayEvent(text::Plural("select_view", n));
}

bool Active() {
    std::lock_guard lk(g_mu);
    return GetTickCount() - g_lastUpdate < 1000;
}

void AnalyzeNext() {
    int job = ++g_job;
    std::thread(Run, job, false).detach();
}

void ScanAndAnalyze() {
    int job = ++g_job;
    std::thread(Run, job, true).detach();
}

bool InMarkerView() {
    std::lock_guard lk(g_mu);
    return g_session && !g_liveView && !g_markers.empty() &&
           (ReticleAliveLocked() || GetTickCount() - g_reticleHiddenAt < 5000);
}

bool MarkerMode() {
    std::lock_guard lk(g_mu);
    DWORD now = GetTickCount();
    return g_session && !g_liveView && !g_markers.empty() && now - g_lastUpdate > 1000 &&
           (ReticleAliveLocked() || (now - g_reticleHiddenAt < 15000 && !g_found.empty()) || g_markerBusy);
}

void NextMarker(int delta) {
    if (g_markerBusy) return;  // a sweep is running: it ends on the first choice
    int job = ++g_markerJob;
    int idx, n;
    {
        std::lock_guard lk(g_mu);
        n = int(g_found.size());
        idx = g_foundIdx;
    }
    if (n == 0) {
        std::thread(SweepMarkers, job).detach();
        return;
    }
    int next = ((idx < 0 ? (delta > 0 ? -1 : 0) : idx) + delta + n) % n;
    std::thread([next, job] {
        g_markerBusy = true;
        GoToFound(next, job);
        g_markerBusy = false;
    }).detach();
}

}  // namespace dbha::analysis
