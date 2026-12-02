// Dialogue / action choices: Scaleform movie MP_TEXTBLOCK_01, one movie per option (verified in the prologue,
// 2026-11-25). The engine calls QDF_setText({sText='$X0101X_…', iButtonID, bIsDefaultSelection, hasTimerBelow, …}),
// QDF_setState({stateName='onDefault'}) to show it, 'onValidate' when picked, 'hide'. The drawn key label ("1".."4")
// is what the player presses; it is not iButtonID, so it is read from the movie.
#include "features/choices.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "game/as3bridge.h"
#include "game/gfx.h"
#include "game/loc.h"
#include "game/uiframe.h"
#include "features/autowalk.h"
#include "features/facing.h"
#include "features/prompts.h"

namespace dbha::choices {
namespace {

struct Choice {
    bool visible = false;
    bool isDefault = false, timed = false;
    std::string label, key;  // read from the movie once drawn
    std::string locKey;      // sText without '$': the game's translation is the label (drawn texts can be split)
    int lockStyle = 0;       // != 0: shown locked (03K shelter choices before the place is usable)
    std::unique_ptr<gfx::Value> root;  // held between onDefault and the read
    DWORD since = 0;
    void* movie = nullptr;
    uint32_t gen = 0;
    void DropRoot() {
        if (root && uiframe::Generation(movie) != gen) gfx::Bury(std::move(root));
        gfx::Drop(std::move(root));  // movie affinity: released in its own movie's context
    }
    Choice() = default;
    Choice(const Choice&) = delete;
    ~Choice() { DropRoot(); }
};

std::mutex g_mu;
std::string g_lastLine;  // g_mu: the last offer said, and when (or when it was last rebuilt)
DWORD g_lastLineAt = 0;

std::map<void*, Choice> g_choices;
DWORD g_batchAt = 0;  // when the pending batch is read

constexpr DWORD kReadDelayMs = 700;  // labels are typed out

void Release(void* movie) {
    std::lock_guard lk(g_mu);
    g_choices.erase(movie);
}

std::string Line(const std::vector<const Choice*>& v) {
    std::string out;
    bool timed = false;
    const Choice* dflt = nullptr;
    for (const Choice* c : v) {
        if (!out.empty()) out += ". ";
        out += c->key.empty() ? c->label : c->key + ": " + c->label;
        timed |= c->timed;
        if (c->isDefault) dflt = c;
    }
    if (timed) out += ". " + (dflt ? text::Format("choice_timed_default", dflt->label) : text::Mod("choice_timed"));
    return out;
}

std::vector<const Choice*> VisibleSorted() {
    std::vector<const Choice*> v;
    for (auto& [m, c] : g_choices)
        if (c.visible && !c.label.empty()) v.push_back(&c);
    std::sort(v.begin(), v.end(), [](const Choice* a, const Choice* b) { return a->key < b->key; });
    return v;
}

void OnTrace(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 2) return;
    std::string tag = gfx::ToString(a[1]);
    if (tag == "QD_UI_DATA.QDF_OnRelease" || tag == "QD_UI_DATA.QDF_Kill" || tag == "MP_TEXTBLOCK_01.QDF_OnRelease") {
        Release(movie);
        return;
    }
    if (tag.rfind("MP_TEXTBLOCK_01.", 0) != 0 || n < 3) return;
    // Choices are offered only while the character stays put: a mod walk or search still running takes the
    // character out of range and the game withdraws them (02K "reason with Todd", 2026-11-27: gone after 0.8 s).
    // Only when the choice is shown (onDefault): 06MA Jericho (2026-11-28) sets the text of an NPC's talk option
    // that is never shown on the way, and stopping at setText ended the walk to Lucy for nothing.
    if (tag == "MP_TEXTBLOCK_01.QDF_setState" && gfx::IsObject(a[2]) &&
        gfx::GetString(a[2], "stateName") == "onDefault" &&
        (autowalk::Active() || prompts::Searching() || facing::Steering())) {
        // Stopped well short of the destination: the offer may belong to something passed on the way (06CB,
        // 2026-11-30: walking to witness 10, decoy 11's "PREGUNTAR A HANK" came up 3.5 m short, unnamed).
        world::Vec3 t;
        world::Pose me;
        float left = autowalk::CurrentTarget(t) && world::PlayerPose(me) ? std::hypot(t.x - me.pos.x, t.z - me.pos.z) : 0;
        LOG("choices: stopping the walk / search (%.1f m short)", left);
        prompts::CancelSearch();
        autowalk::Cancel(true);
        facing::CancelSteer();
        if (left > 2.5f) speech::SayEvent(text::Plural("walk_short", int(std::lround(left))));
    }
    std::lock_guard lk(g_mu);
    Choice& c = g_choices[movie];
    if (tag == "MP_TEXTBLOCK_01.QDF_setText" && gfx::IsObject(a[2])) {
        c.isDefault = gfx::GetBool(a[2], "bIsDefaultSelection", false);
        c.timed = gfx::GetBool(a[2], "hasTimerBelow", false);
        c.label.clear();
        c.key.clear();
        c.locKey = gfx::GetString(a[2], "sText");
        if (!c.locKey.empty() && c.locKey[0] == '$') c.locKey.erase(0, 1);
        c.lockStyle = int(gfx::GetNumber(a[2], "iLockStyle", 0));
        if (!c.locKey.empty()) loc::Prefetch(c.locKey);
    } else if (tag == "MP_TEXTBLOCK_01.QDF_setState" && gfx::IsObject(a[2])) {
        std::string st = gfx::GetString(a[2], "stateName");
        if (st == "onDefault") {
            gfx::Value root;
            if (!gfx::GetMember(a[0], "root", &root) || !gfx::IsObject(root)) return;
            c.DropRoot();
            c.root = std::make_unique<gfx::Value>();
            c.root->CopyFrom(root);
            c.movie = movie;
            c.gen = uiframe::Generation(movie);
            c.since = GetTickCount();
            c.visible = true;
            if (!g_batchAt) g_batchAt = c.since + kReadDelayMs;
        } else if (st == "onValidate") {
            if (!c.label.empty()) speech::SayEvent(text::Format("choice_picked", c.label));
            g_lastLine.clear();  // the next offer is new even with the same options
            // The chosen option is not "hidden" before the next offer reuses the other option movies (01MB painting,
            // 2026-12-01: "1: RABIA. 2: HUMANIDAD. 2: CONFORT..." kept the theme just chosen): it is gone.
            c.visible = false;
            c.DropRoot();
        } else if (st == "hide") {
            c.visible = false;
            c.DropRoot();
        }
    }
}

// Movie affinity (uiframe::Current): every option is its own MP_TEXTBLOCK_01 movie, so each is read in its own
// frame; the line is spoken once all are read (or 500 ms after the batch was due).
void Frame(void* cur) {
    std::lock_guard lk(g_mu);
    if (!g_batchAt || GetTickCount() < g_batchAt) return;
    int read = 0;
    for (auto& [m, c] : g_choices) {
        if (!c.root) continue;
        if (uiframe::Generation(m) != c.gen) {
            c.DropRoot();
            continue;
        }
        if (m != cur) continue;
        std::string label, key;
        for (auto& t : gfx::CollectTexts(*c.root)) {
            std::string s = text::Clean(t);
            if (s.size() > label.size()) label = s;
        }
        for (auto& t : gfx::CollectTexts(*c.root)) {
            std::string s = text::Clean(t);
            if (!s.empty() && s.size() <= 3 && s != label) key = s;
        }
        // The game's own text for the option's key: locked options draw their label in pieces ("[" was read).
        std::string tr = c.locKey.empty() ? std::string() : text::Clean(loc::Translate(c.locKey));
        if (!tr.empty()) label = tr;
        if (c.lockStyle) label = text::Format("choice_locked", label);
        LOG("choices: '%s' key '%s' lock %d -> '%s'", c.locKey.c_str(), key.c_str(), c.lockStyle, label.c_str());
        c.label = label;
        c.key = key;
        c.DropRoot();
        ++read;
    }
    bool waiting = false;
    for (auto& [m, c] : g_choices) waiting = waiting || (c.root && uiframe::Generation(m) == c.gen);
    if (waiting && GetTickCount() < g_batchAt + 500) return;
    g_batchAt = 0;
    auto v = VisibleSorted();
    std::string line = Line(v);
    LOG("choices: %d read, '%s'", read, line.c_str());
    // The game rebuilds an open choice now and then with its options in another order (01MB speed chess, 2026-12-01:
    // "1: GANA. 2: PIERDE. 3: EMPATA" said every 1.5 s for 12 s). The same line while nothing was picked is not new.
    const DWORD now = GetTickCount();
    if (!line.empty() && line == g_lastLine && now - g_lastLineAt < 20000) {
        g_lastLineAt = now;
        LOG("choices: same offer again; not repeated");
        return;
    }
    g_lastLine = line;
    g_lastLineAt = now;
    if (!line.empty()) speech::SayEvent(line);
    // An optional single offer ("1: HABLAR" while passing Alice, 03K) is not a decision point: the walk it stopped
    // goes on (the offer stays available while in range).
    bool timed = false;
    for (auto* c : v) timed |= c->timed;
    if (v.size() == 1 && !timed && autowalk::ResumeRecent(3000)) LOG("choices: optional offer; walk resumed");
}

}  // namespace

void Init() {
    as3::On("DBHA_trace", OnTrace);
    uiframe::On(Frame);
}

bool AnyShown() {
    std::lock_guard lk(g_mu);
    return !VisibleSorted().empty();
}

bool TimedShown() {
    static std::atomic<bool> last{false};
    std::unique_lock lk(g_mu, std::try_to_lock);
    if (!lk.owns_lock()) return last;  // the UI thread is updating the choices: keep the last answer one frame
    bool t = false;
    for (auto& [m, c] : g_choices) t = t || (c.visible && c.timed);
    last = t;
    return t;
}

bool SpeakCurrent() {
    std::lock_guard lk(g_mu);
    auto v = VisibleSorted();
    if (v.empty()) return false;
    speech::Say(Line(v));
    return true;
}

}  // namespace dbha::choices
