#include "features/preconstruct.h"
#include "features/screens.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <mutex>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "core/history.h"
#include "features/autowalk.h"
#include "features/facing.h"
#include "features/prompts.h"
#include "features/scanner.h"
#include "features/subtitles.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "game/as3bridge.h"
#include "game/gfx.h"
#include "game/loc.h"
#include "game/objectives.h"
#include "features/scenes.h"
#include "game/uiframe.h"

namespace dbha::screens {
namespace {

// "[object MENU_MAIN_01]" -> "MENU_MAIN_01"
std::string ClassName(const gfx::Value& obj) {
    gfx::Value r;
    if (!gfx::Invoke(obj, "toString", &r)) return {};
    std::string s = gfx::ToString(r);
    if (s.rfind("[object ", 0) == 0 && s.size() > 9) s = s.substr(8, s.size() - 9);
    return s;
}

std::string Join(const std::vector<std::string>& parts, const char* sep) {
    std::string out;
    for (auto& p : parts) {
        std::string c = text::Clean(p);
        if (c.empty()) continue;
        if (!out.empty()) out += sep;
        out += c;
    }
    return out;
}

// AS3 calls arrive at method entry (before the method ran): a screen in QDF_show is still hidden and a component in
// onFocus may not be drawn yet, and texts may not be localized yet. So the handlers only take a reference, and the
// reading happens a little later on the UI thread (uiframe).
struct Pending {
    std::unique_ptr<gfx::Value> obj;  // heap: a held Value must not move
    void* movie = nullptr;
    DWORD since = 0;
    uint32_t gen = 0;
    explicit operator bool() const { return obj != nullptr; }
    void Set(const gfx::Value& v, void* m) {
        obj = std::make_unique<gfx::Value>();
        obj->CopyFrom(v);
        movie = m;
        since = GetTickCount();
        gen = uiframe::Generation(m);
    }
    bool Stale() const { return obj && uiframe::Generation(movie) != gen; }
    Pending() = default;
    Pending(Pending&&) = default;
    Pending& operator=(Pending&& o) {
        Clear();
        obj = std::move(o.obj);
        movie = o.movie;
        since = o.since;
        gen = o.gen;
        return *this;
    }
    ~Pending() { Clear(); }
    void Clear() {
        if (Stale()) gfx::Bury(std::move(obj));
        gfx::Drop(std::move(obj));  // movie affinity: released in its own movie's context
    }
    DWORD Age() const { return GetTickCount() - since; }
};

Pending g_show, g_value, g_desc;
Pending g_pwPage;  // police terminal case file shown (MainDisplay.show), read once its typewriter is done
Pending g_pwScan;  // its "scan all files" entry shown (typed out too)
std::vector<Pending> g_showQ;  // further shows waiting behind g_show (a screen and its popup arrive together)
// Focus reports waiting to become visible. Hidden menus built in the background also focus their components, so
// this is a short queue: the newest report that is shown wins, older ones are dropped.
std::vector<Pending> g_focusQ;
// Per movie: the non-interactive texts last spoken or seen (screen title, messages, the focused option's
// description). After a focus or value change the screen is read again and only new lines are spoken.
std::map<void*, std::vector<std::string>> g_snap;
void* g_lastFocusObj = nullptr;
std::string g_lastFocusText;
DWORD g_lastFocusTick = 0;

constexpr DWORD kShowDelayMs = 500;      // screens fade in: read once the show tweens are done
constexpr DWORD kFocusMaxWaitMs = 4000;  // a focused component that never becomes visible was a background menu
constexpr DWORD kDescDelayMs = 350;      // descriptions fade in after the change

// Decorative read-outs drawn around HUD elements ("003.3", "057.2"): digits and dots only, no unit.
bool Decoration(const std::string& s) {
    if (s == "DISTANCE NOT SET") return true;  // MP_GPS_01 placeholder
    bool dot = false;
    for (char c : s) {
        if (c == '.') dot = true;
        else if (!(isdigit((unsigned char)c) || c == ' ' || c == '/')) return false;
    }
    return dot;
}

// A counter drawn as "1/10" (survey question number, "<QD_BIG>1<QD_THIN>/10") is read "1 of 10": a screen reader
// says "1/10" as a fraction or a date.
std::string Counter(const std::string& s) {
    size_t slash = s.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= s.size() || s.size() > 9) return s;
    for (size_t i = 0; i < s.size(); ++i)
        if (i != slash && !isdigit((unsigned char)s[i])) return s;
    return text::Format("n_of_m", s.substr(0, slash), s.substr(slash + 1));
}

std::vector<std::string> ScreenTexts(const gfx::Value& root, bool rootHidden) {
    gfx::WalkOptions opt;
    opt.ignoreRootVisibility = rootHidden;
    opt.skipComponents = true;
    std::vector<std::string> out;
    for (auto& t : gfx::CollectTexts(root, opt)) {
        std::string c = text::Clean(t);
        if (c.empty() || Decoration(c)) continue;
        out.push_back(Counter(c));
    }
    return out;
}

// Glitched text (05K: Kara's name coming back in ten steps, "M# #@m3*5 &a@.r+" ... "MY NAME IS KARA"): a screen
// reader would spell the symbols. Said as "distorted text, N% legible", plus its letters once most are readable.
std::string Glitched(const std::string& t) {
    int sym = 0, letters = 0, total = 0;
    for (size_t i = 0; i < t.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(t[i]);
        if ((c & 0xc0) == 0x80 || c == ' ') continue;  // UTF-8 continuation bytes, spaces
        ++total;
        if (strchr("#@*&+", c)) ++sym;
        else if (isalpha(c) || c >= 0xc0) ++letters;
    }
    if (sym < 2 || total == 0) return t;
    int pct = int(std::lround(letters * 10.0 / total)) * 10;
    std::string out = text::Format("glitch_text", std::to_string(pct));
    if (pct >= 60) {
        std::string clean;
        for (size_t i = 0; i < t.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(t[i]);
            bool keep = isalpha(c) || c >= 0x80 || (c == ' ' && !clean.empty() && clean.back() != ' ');
            if (keep) clean += char(c);
        }
        while (!clean.empty() && clean.back() == ' ') clean.pop_back();
        if (!clean.empty()) out += ": " + clean;
    }
    return out;
}

// Joins HUD fragments. A fragment without letters or digits ("%", "-") or a unit glued to a number belongs to the
// previous one: "48" + "%" -> "48 %", not "48. %".
std::string JoinClean(const std::vector<std::string>& v, const char* sep) {
    std::string out;
    for (auto s : v) {
        while (!s.empty() && (s.back() == '-' || s.back() == ' ')) s.pop_back();  // "PROBABILIDAD DE ÉXITO -"
        if (s.empty()) continue;
        bool alnum = false;
        for (unsigned char c : s)
            if (isalnum(c) || c >= 0x80) alnum = true;
        bool prevNumber = !out.empty() && isdigit((unsigned char)out.back());
        if (!out.empty()) out += (!alnum || (prevNumber && s.size() <= 2)) ? " " : sep;
        out += s;
    }
    return out;
}

void ScheduleDescription(const gfx::Value& component, void* movie) {
    gfx::Value root;
    if (!gfx::GetMember(component, "root", &root) || !gfx::IsObject(root)) return;
    g_desc.Set(root, movie);
}

// Reads the movie's visible non-interactive text and speaks the lines that were not there at the last read.
// Text being typed out by an animation ("ENCUE" before "ENCUENTRA AL CAPITÁN ALLEN") is a prefix of a full line.
bool IsPrefixOfAny(const std::string& t, const std::vector<std::string>& v) {
    for (auto& o : v)
        if (o.size() > t.size() && o.compare(0, t.size(), t) == 0) return true;
    return false;
}

// stable: if given, only texts also present in this earlier read are spoken; the others (still being typed or
// animated) stay out of the snapshot so a later read speaks them.
// Glitch animations (the programming wall's "NO TE MUEVAS" drawn as "NO TE MZEVAS", "NO T& MUEVAS", 02K) make
// near-copies of one text: two texts are the same line when at most 2 edits apart (short texts only).
bool NearSame(const std::string& a, const std::string& b) {
    if (a == b) return true;
    size_t n = a.size(), m = b.size();
    if (n < 6 || m < 6 || n > 80 || m > 80 || (n > m ? n - m : m - n) > 2) return false;
    std::vector<int> d(m + 1), e(m + 1);
    for (size_t j = 0; j <= m; ++j) d[j] = int(j);
    for (size_t i = 1; i <= n; ++i) {
        e[0] = int(i);
        int rowMin = e[0];
        for (size_t j = 1; j <= m; ++j) {
            e[j] = std::min({d[j] + 1, e[j - 1] + 1, d[j - 1] + (a[i - 1] != b[j - 1])});
            rowMin = std::min(rowMin, e[j]);
        }
        if (rowMin > 2) return false;
        std::swap(d, e);
    }
    return d[m] <= 2;
}

std::atomic<DWORD> g_objReviewUntil{0};  // the O key's right-button hold (ReviewObjectives)
std::atomic<DWORD> g_objListSeenAt{0};   // last read of the objective list or the countdown (SpeakNewTexts)
std::atomic<DWORD> g_taskListSeenAt{0};  // last read of the objective list itself
std::string g_lastClock;  // the countdown last said, and when (SpeakNewTexts, UI thread)
DWORD g_lastClockAt = 0;

// HUD lines spoken lately (any movie): a glitched copy of one of them is not new.
std::vector<std::pair<DWORD, std::string>> g_recentHud;
// Objective lines already said (scenes::Hash of the text: the list's TextField and the loc text differ in line
// breaks and markup). Fed by the objective list and by objective changes caught while the list is hidden.
std::set<uint64_t> g_heardObjectives;
// When the task hook (ProcessObjectives) said an objective: the big banner the game draws a moment later says the same.
std::map<uint64_t, DWORD> g_objSaidAt;

void SpeakNewTexts(const gfx::Value& root, void* movie, const char* why, bool event, bool silent = false,
                   const std::vector<std::string>* stable = nullptr) {
    auto now = ScreenTexts(root, false);
    // The preconstruction timeline: a running timer and its key letters (features/preconstruct says the keys).
    if (ClassName(root) == "MP_TIMELINE_PRECONSTRUCT") {
        preconstruct::NoteTimelineTexts(now);
        return;
    }
    // The breakout timer's flip-clock digits are separate texts ("-0", "0:", ".", "9:" ...; 05K, 2026-11-29) whose
    // joined order is not the clock's: only its label is read, followed by the clock from the movie's whole-time
    // fields ("-00:10:00" (the previous second) and "-00:09:59", partly hidden; the smaller is now).
    // Reconstruction / memory video timelines (06CB): the game draws its scrub keys as letters ("A", "D"), the running
    // time ("00:000", "01:627", "18:25:47") and its exit label ($GUI_ACTION_EXIT, the game's Tab). They were read as
    // "LOCALIZA AL SOSPECHOSO. A. D. 18:25:47. Salir"; features/reconstruct says the mod's keys: the title only.
    if (ClassName(root) == "MP_TIMELINE_01" || ClassName(root) == "MP_TIMELINE_TRACKING") {
        std::string exitLabel = text::Clean(loc::Translate("GUI_ACTION_EXIT"));
        std::erase_if(now, [&](const std::string& t) {
            std::string c = text::Clean(t);
            if (c.size() <= 1) return true;
            if (!exitLabel.empty() && _stricmp(c.c_str(), exitLabel.c_str()) == 0) return true;
            for (unsigned char ch : c)
                if (!isdigit(ch) && ch != ':' && ch != '.' && ch != ' ') return false;
            return true;
        });
    }
    const bool timer = ClassName(root) == "GLOBAL_BREAKOUT_TIMER";
    std::string clock;
    if (timer) {
        std::erase_if(now, [](const std::string& t) {
            for (unsigned char c : t)
                if (isalpha(c) || c >= 0x80) return false;
            return true;
        });
        gfx::WalkOptions all;
        all.ignoreRootVisibility = true;
        all.includeHidden = true;
        all.minAlpha = 0;
        all.maxDepth = 16;
        int best = -1;
        for (auto& t : gfx::CollectTexts(root, all)) {
            int h = 0, m = 0, sec = 0;
            const char* c = t.c_str();
            if (*c == '-') ++c;
            if (strlen(c) == 8 && sscanf_s(c, "%2d:%2d:%2d", &h, &m, &sec) == 3 && c[2] == ':' && c[5] == ':') {
                int v = h * 3600 + m * 60 + sec;
                if (best < 0 || v < best) best = v;
            }
        }
        if (best >= 0) {
            int m = best / 60, sec = best % 60;
            if (m) clock = text::Plural("minutes", m);
            if (sec || !m) clock += (clock.empty() ? "" : " ") + text::Plural("seconds", sec);
        }
    }
    auto& prev = g_snap[movie];
    auto has = [](const std::vector<std::string>& v, const std::string& t) {
        return std::find(v.begin(), v.end(), t) != v.end();
    };
    DWORD tick = GetTickCount();
    std::erase_if(g_recentHud, [&](auto& r) { return tick - r.first > 20000; });
    auto nearAny = [](const std::vector<std::string>& v, const std::string& t) {
        for (auto& u : v)
            if (NearSame(u, t)) return true;
        return false;
    };
    const bool listAsked = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0 || GetTickCount() < g_objReviewUntil;
    std::vector<std::string> added, keep;
    for (auto& t : now) {
        bool unstable = stable && !has(*stable, t);
        if (!unstable) keep.push_back(t);
        if (unstable || has(prev, t) || IsPrefixOfAny(t, now) || IsPrefixOfAny(t, prev)) continue;
        bool glitch = nearAny(added, t) || nearAny(prev, t);
        // Lines heard lately are not new, unless the player asked for the objectives (O): the list is then read
        // whole (01MB, 2026-12-01: O 5 s after "VE AL PISO DE ARRIBA..." was shown said nothing).
        if (!(listAsked && ClassName(root) == "MP_TASK_LIST"))
            for (auto& r : g_recentHud)
                if (NearSame(r.second, t)) glitch = true;
        if (!glitch) added.push_back(t);
    }
    prev = std::move(keep);
    // Objective titles animate in as separate letters ("SAL DEL AUTOBÚS. A. L. D. E. U…", 03K; "SALVA A ALICE. A. L.
    // V…", 02K): several one-letter texts in one read are those pieces, not words.
    auto oneLetter = [](const std::string& t) {
        std::string c = text::Clean(t);
        size_t cps = 0;
        for (unsigned char ch : c) cps += (ch & 0xc0) != 0x80;
        return cps == 1;
    };
    if (std::count_if(added.begin(), added.end(), oneLetter) >= 3) std::erase_if(added, oneLetter);
    // A running percentage ("/ 52%": Zlatko's memory reset gauge, 05K, ticks every second): said in steps of 25
    // (and at 100), not at every change. The full sentence around it still comes with its own text.
    {
        static std::map<void*, int> lastPct;
        std::erase_if(added, [&](const std::string& t) {
            std::string c = text::Clean(t);
            size_t i = 0;
            while (i < c.size() && (c[i] == '/' || c[i] == ' ')) ++i;
            size_t d = i;
            while (d < c.size() && isdigit(static_cast<unsigned char>(c[d]))) ++d;
            if (d == i || d - i > 3) return false;
            size_t e = d;
            while (e < c.size() && c[e] == ' ') ++e;
            if (e + 1 != c.size() || c[e] != '%') return false;
            int pct = atoi(c.c_str() + i);
            auto it = lastPct.find(movie);
            if (it != lastPct.end() && pct != 100 && std::abs(pct - it->second) < 25) return true;
            lastPct[movie] = pct;
            return false;
        });
    }
    // The objective list is a new movie each time the game shows it (an objective done or added): say only the lines
    // not heard before, unless the player holds the right button to review the objectives (02M, 2026-11-28).
    if ((ClassName(root) == "MP_TASK_LIST" || timer) && !now.empty()) g_objListSeenAt = GetTickCount();
    if (ClassName(root) == "MP_TASK_LIST" && !now.empty()) g_taskListSeenAt = GetTickCount();
    if (ClassName(root) == "MP_TASK_LIST") {
        bool review = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0 || GetTickCount() < g_objReviewUntil;
        if (!review)
            std::erase_if(added, [&](const std::string& t) { return g_heardObjectives.count(scenes::Hash(t)) != 0; });
        for (auto& t : now) g_heardObjectives.insert(scenes::Hash(t));
    }
    // An objective the task hook already said comes back as the game's banner a second later (01MB, 2026-12-01:
    // "ADMINISTRALE. A CARL SU MEDICINA" from the hook, then the banner "ADMINISTRALE A CARL SU MEDICINA").
    // Never while the player asked for the list (O): it is read in full then.
    const bool asked = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0 || GetTickCount() < g_objReviewUntil;
    if (!asked)
        std::erase_if(added, [&](const std::string& t) {
            auto it = g_objSaidAt.find(scenes::Hash(t));
            return it != g_objSaidAt.end() && tick - it->second < 8000;
        });
    // The timer movie can stay up between two reads: its label is then not new, but the clock is (05K, 2026-11-29: O
    // showed the view and nothing was said). A clock that changed and was not said in the last 5 s brings it back.
    if (timer && !clock.empty() && added.empty() && !now.empty() && clock != g_lastClock &&
        tick - g_lastClockAt > 5000)
        added.push_back(now.front());
    if (timer && !clock.empty() && !added.empty()) {
        g_lastClock = clock;
        g_lastClockAt = tick;
    }
    if (!silent)
        for (auto& t : added) g_recentHud.emplace_back(tick, t);
    for (auto& t : added) t = Glitched(t);
    if (timer && !clock.empty())
        for (auto& t : added) t += ": " + clock;
    // Tutorials that teach the mouse ("hold the right button to see your objectives") are said the mod's way: a
    // replacement line per tutorial key, "tuto_<loc key>" in the mod's strings (template section 10).
    if (!added.empty() && ClassName(root) == "GLOBAL_TUTORIAL_01") {
        unsigned long at = 0;
        std::string key = subtitles::LastTutorial(at);
        if (!key.empty() && GetTickCount() - at < 15000 && text::Has("tuto_" + key)) {
            LOG("tutorial %s: mod text instead of '%s'", key.c_str(), JoinClean(added, ". ").c_str());
            added = {text::Mod(("tuto_" + key).c_str())};
        }
    }
    std::string line = JoinClean(added, ". ");
    if (!line.empty() && (timer || ClassName(root) == "MP_TASK_LIST")) history::Add(history::kObjectives, line);
    if (line.empty() || silent) return;
    LOG("%s: '%s'", why, line.c_str());
    if (event) speech::SayEvent(line);
    else speech::Say(line);
}

void ReviewObjectivesImpl() {
    static std::atomic<bool> busy{false};
    if (busy.exchange(true)) return;
    g_objReviewUntil = GetTickCount() + 4500;
    LOG("keys: O (objectives view)");
    std::thread([] {
        const DWORD pressed = GetTickCount();
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = MOUSEEVENTF_RIGHTDOWN;
        SendInput(1, &in, sizeof in);
        Sleep(3000);
        in.mi.dwFlags = MOUSEEVENTF_RIGHTUP;
        SendInput(1, &in, sizeof in);
        // The game shows no objectives during a talk or a cutscene (06CB, 2026-11-30: O during Hank's line right
        // after CONTINUA said nothing, and the 60 s ran out): never leave the key silent.
        Sleep(1000);
        // Point at the current goal's place again, whether or not the game showed its list (it was said only the
        // first time: 01C / 01MB, 2026-12-01).
        scanner::RepeatObjective();
        if (int(g_objListSeenAt.load() - pressed) < 0) {
            std::string last = history::Last(history::kObjectives);
            LOG("objectives: the game showed none; last '%s'", last.c_str());
            speech::Say(last.empty() ? text::Mod("objectives_unavailable")
                                     : text::Format("objectives_unavailable_last", last));
        }
        busy = false;
    }).detach();
}

void ReadDescription() { SpeakNewTexts(*g_desc.obj, g_desc.movie, "desc", false); }

// ---- HUD watcher: any C++ -> AS3 call (QDF_*) on a movie schedules a re-read of that movie's text. Covers
// tutorials, objective / clue labels, gauges, scene cards and other HUD movies with one mechanism.
std::map<void*, Pending> g_watch;
std::map<void*, bool> g_watchSilent;  // scheduled by a hide call: only refresh the snapshot
// Reads per scheduled movie: stage 0 at 300 ms only samples; stage 1 at 550 ms speaks what did not change since
// (typing animations); stage 2 at 1.8 s speaks anything that appeared late (key glyphs, slow tweens).
std::map<void*, int> g_watchStage;
std::map<void*, std::vector<std::string>> g_watchSample;
constexpr DWORD kWatchDelayMs = 300;

bool Watched(const std::string& tag) {
    // tag = "<Class>.<method>"
    static const char* kSkipClass[] = {"GLOBAL_ACTION_01.", "GLOBAL_SUBTITLES_01.", "MENU_", "GLOBAL_LOADING_01.",
                                       "GLOBAL_LOADING_BARPMU.", "MP_TEXTBLOCK_01.", "MP_ANALYSE_RETICLE."};
    for (const char* c : kSkipClass)
        if (tag.rfind(c, 0) == 0) return false;
    static const char* kSkipMethod[] = {".QDF_GetVariable", ".QDF_Play", ".QDF_Pause", ".QDF_KeepAlive",
                                        ".QDF_SendEvent", ".QDF_Kill", ".QDF_OnRelease", ".QDF_GetLabel",
                                        ".QDF_OnLanguageChanged"};
    for (const char* m : kSkipMethod) {
        size_t n = strlen(m);
        if (tag.size() >= n && tag.compare(tag.size() - n, n, m) == 0) return false;
    }
    return true;
}

// A movie about to be unloaded (it is still alive during these calls): release everything held for it now, since
// a held Value released after its movie died would unlink itself from freed memory.
void DropMovie(void* movie) {
    if (g_show && g_show.movie == movie) g_show.Clear();
    for (size_t i = 0; i < g_showQ.size();) {
        if (g_showQ[i].movie == movie) g_showQ.erase(g_showQ.begin() + i);
        else ++i;
    }
    if (g_value && g_value.movie == movie) g_value.Clear();
    if (g_desc && g_desc.movie == movie) g_desc.Clear();
    for (size_t i = 0; i < g_focusQ.size();) {
        if (g_focusQ[i].movie == movie) g_focusQ.erase(g_focusQ.begin() + i);
        else ++i;
    }
    g_watch.erase(movie);
    g_watchSilent.erase(movie);
    g_watchStage.erase(movie);
    g_watchSample.erase(movie);
    g_snap.erase(movie);
}

bool EndsWith(const std::string& s, const char* suffix) {
    size_t n = strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

// The movie's document class ("MENU_PAUSE_01", "GLOBAL_TUTORIAL_01"), cached per movie.
std::map<void*, std::string> g_movieClass;
// Menu screens shown and not hidden yet (pause, options, main menu…): gameplay assists that move the camera or the
// character stay off while one is open.
std::mutex g_menuMu;
std::set<void*> g_openMenus;
DWORD g_menuClosedAt = 0;  // when the last open menu went away (its closing key must not reach gameplay keys)

void EraseMenu(void* movie) {  // g_menuMu held
    if (g_openMenus.erase(movie) && g_openMenus.empty()) g_menuClosedAt = GetTickCount();
}

// Relationship / software-instability notices (GLOBAL_GAUGE_BENDING): the arrow is a picture. Its iState is
// BendingState in the movie's AS3: -1 none, 0 increase, 1 decrease, 2 unlocked, 3 locked, 4 / 5 increase / decrease
// to a new level (the adjective then names it). Read at the next show of that movie.
std::atomic<int> g_gaugeState{-1};

void OnShow(void* movie, const gfx::Value* a, unsigned n);

void OnTrace(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 2 || !gfx::IsObject(a[0])) return;
    std::string tag = gfx::ToString(a[1]);
    if (tag == "GLOBAL_GAUGE_BENDING.QDF_setText" && n >= 3 && gfx::IsObject(a[2]))
        g_gaugeState = int(gfx::GetNumber(a[2], "iState", -1));
    if (tag == "MAIN_MENU_FLOWCHART.QDF_initAllStates" || tag == "GLOBAL_SCENE_LOCATION.QDF_show") {
        std::lock_guard lk(g_menuMu);  // a chapter starts: whatever menu was open is gone
        if (!g_openMenus.empty()) g_menuClosedAt = GetTickCount();
        g_openMenus.clear();
    }
    // MENU_OPTIONS_PC shows and hides through QDF_onShow / QDF_onHide, never QDF_show (extract/as3, 2026-11-28): Enter
    // in its category list reached gameplay keys (a look-around sweep started).
    // It also reports no focus for its category list: read it as a shown screen (title, focused category).
    if (tag.rfind("MENU_", 0) == 0 && EndsWith(tag, ".QDF_onShow")) {
        {
            std::lock_guard lk(g_menuMu);
            g_openMenus.insert(movie);
        }
        OnShow(movie, a, n);
    }
    if (EndsWith(tag, ".QDF_hide") || EndsWith(tag, ".QDF_onHide") || EndsWith(tag, ".QDF_OnRelease") ||
        EndsWith(tag, ".QDF_Kill")) {
        std::lock_guard lk(g_menuMu);
        EraseMenu(movie);
        if (tag == "GLOBAL_LOADING_BARPMU.QDF_hide") g_openMenus.clear();  // a level is loaded: no menu is open
    }
    if (EndsWith(tag, ".QDF_OnRelease") || EndsWith(tag, ".QDF_Kill")) {
        DropMovie(movie);
        g_movieClass.erase(movie);
        return;
    }
    if (!Watched(tag)) return;
    // A panel the player asked for (the objectives in the mind palace: MP_TASK_LIST.QDF_onShow) is read in full
    // every time, even if nothing changed since the last read.
    if (EndsWith(tag, ".QDF_onShow")) g_snap.erase(movie);
    auto it = g_watch.find(movie);
    if (it != g_watch.end()) return;  // already scheduled: read once after the burst
    gfx::Value root;
    if (!gfx::GetMember(a[0], "root", &root) || !gfx::IsObject(root)) return;
    auto& cls = g_movieClass[movie];
    if (cls.empty()) {
        cls = ClassName(root);  // the main timeline is the document class instance
        if (cls.empty()) cls = "?";
        LOG("movie %p is %s", movie, cls.c_str());
    }
    // Menus speak through focus / show / descriptions; these movies have their own modules or are noise.
    if (!Watched(cls + ".")) return;
    g_watch[movie].Set(root, movie);
    std::string low = tag;
    for (auto& ch : low) ch = char(tolower((unsigned char)ch));
    g_watchSilent[movie] = low.find("hide") != std::string::npos;
}

// Reads a scheduled movie every 400 ms from 300 ms on, and speaks once two reads in a row are identical (text being
// typed out letter by letter, like the analysis read-outs, can take seconds), or after 6 s.
void ProcessWatch(void* cur) {
    for (auto it = g_watch.begin(); it != g_watch.end();) {
        void* m = it->first;
        if (m != cur) {  // movie affinity: read in its own movie's frame
            ++it;
            continue;
        }
        DWORD age = it->second.Age();
        const gfx::Value& root = *it->second.obj;
        if (g_watchSilent[m]) {
            if (age < 1200) {  // hide tweens take longer
                ++it;
                continue;
            }
            SpeakNewTexts(root, m, "hud", true, true);
        } else {
            int& stage = g_watchStage[m];
            if (age < kWatchDelayMs + DWORD(stage) * 400) {
                ++it;
                continue;
            }
            auto now = ScreenTexts(root, false);
            // Panels often fade in a second after the call: an empty read only counts as settled after 3 s.
            bool settled = stage > 0 && now == g_watchSample[m] && (!now.empty() || age > 3000);
            static int dbg = 0;
            if (dbg++ < 40)
                LOG("watch %s stage %d age %lu texts %zu settled %d first '%s'", g_movieClass[m].c_str(), stage, age,
                    now.size(), settled, now.empty() ? "" : now[0].c_str());
            if (!settled && age < 6000) {
                g_watchSample[m] = std::move(now);
                ++stage;
                ++it;
                continue;
            }
            static int dumps = 0;
            if ((g_movieClass[m] == "GLOBAL_TUTORIAL_01" || g_movieClass[m] == "GLOBAL_BREAKOUT_TIMER") && dumps++ < 6)
                gfx::DumpTree(root, 14);  // discovery: the timer's digit fields (05K countdown, 2026-11-29)
            SpeakNewTexts(root, m, "hud", true);
        }
        g_watchStage.erase(m);
        g_watchSample.erase(m);
        it = g_watch.erase(it);
    }
}

void OnFocus(void* movie, const gfx::Value* a, unsigned n) {
    static int dbg = 0;
    if (dbg++ < 400) LOG("DBHA_focus %p n=%u type %#x", movie, n, n ? a[0].type : 0);
    if (n < 1 || !gfx::IsObject(a[0])) return;
    for (auto& p : g_focusQ)
        if (p.obj->data == a[0].data) return;  // subclass onFocus calling super.onFocus
    if (g_focusQ.size() >= 8) g_focusQ.erase(g_focusQ.begin());
    g_focusQ.emplace_back();
    g_focusQ.back().Set(a[0], movie);
}

void OnValue(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 1 || !gfx::IsObject(a[0])) return;
    if (a[0].data != g_lastFocusObj) return;  // list containers also have onPadUp/onPadDown
    if (g_value && g_value.obj->data == a[0].data) return;
    g_value.Set(a[0], movie);
}

void OnShow(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 1 || !gfx::IsObject(a[0])) return;
    {
        std::string cls = ClassName(a[0]);
        if (cls.rfind("MENU_", 0) == 0) {
            std::lock_guard lk(g_menuMu);
            g_openMenus.insert(movie);
        }
    }
    if (g_show && g_show.obj->data == a[0].data) return;
    for (auto& q : g_showQ)
        if (q.obj->data == a[0].data) return;
    if (g_show) {
        g_showQ.emplace_back();
        g_showQ.back().Set(a[0], movie);
        return;
    }
    g_show.Set(a[0], movie);
}

// The button-hint bar ("ATRÁS" Esc, "SELECCIONAR" Intro) is not the screen's message (rule 20; the pause menu's
// title read "PAUSA. ATRÁS. SELECCIONAR"). Its labels are the game's own strings; a key glyph next to one goes too.
void DropButtonHints(std::vector<std::string>& texts) {
    static const char* kKeys[] = {"GUI_MENU_BUTTON_SELECT", "GUI_MENU_BUTTON_BACK", "GUI_ACTION_BACK",
                                  "GUI_ACTION_FLOWCHART_BACK"};
    std::vector<std::string> hints;
    for (auto* k : kKeys) {
        std::string t = text::Clean(loc::Translate(k));  // resolved after the first lookups (asynchronous)
        if (!t.empty()) hints.push_back(t);
    }
    if (hints.empty()) return;
    auto isHint = [&](const std::string& t) {
        for (auto& h : hints)
            if (_stricmp(h.c_str(), t.c_str()) == 0) return true;
        return false;
    };
    auto glyph = [](const std::string& t) { return t.size() <= 6 && t.find(' ') == std::string::npos; };
    std::vector<bool> drop(texts.size(), false);
    for (size_t i = 0; i < texts.size(); ++i)
        if (isHint(texts[i])) {
            drop[i] = true;
            if (i + 1 < texts.size() && glyph(texts[i + 1])) drop[i + 1] = true;
        }
    std::vector<std::string> out;
    for (size_t i = 0; i < texts.size(); ++i)
        if (!drop[i]) out.push_back(texts[i]);
    texts.swap(out);
}

void ReadShow() {
    const gfx::Value& scr = *g_show.obj;
    std::string cls = ClassName(scr);
    if (cls == "POLICEWORKS_INTERFACE_01") return;  // its case file pages speak themselves (ReadPwPage)
    if (cls == "MENU_MAIN_01") {  // its button labels tell the game's text language
        std::vector<std::string> labels;
        for (auto& it : gfx::CollectTextItems(scr)) labels.push_back(it.text);
        text::DetectFromMenuLabels(labels);
    }
    gfx::WalkOptions opt;
    opt.ignoreRootVisibility = true;
    opt.skipComponents = true;
    auto texts = ScreenTexts(scr, true);
    auto& snap = g_snap[g_show.movie];  // a popup adds to its screen's snapshot
    for (auto& t : texts)
        if (std::find(snap.begin(), snap.end(), t) == snap.end()) snap.push_back(t);
    DropButtonHints(texts);
    // A screen and its popup show together (MENU_SURVEY_TADIDAS + its QDPopup): the message once.
    {
        static std::map<void*, std::pair<DWORD, std::vector<std::string>>> said;
        DWORD now = GetTickCount();
        auto& [at, prev] = said[g_show.movie];
        if (now - at > 3000) prev.clear();
        std::erase_if(texts, [&](const std::string& t) { return std::find(prev.begin(), prev.end(), t) != prev.end(); });
        prev.insert(prev.end(), texts.begin(), texts.end());
        at = now;
    }
    std::string line = JoinClean(texts, ". ");
    if (cls == "GLOBAL_GAUGE_BENDING") {
        int st = g_gaugeState.exchange(-1);
        if (st >= 0 && st <= 5 && !line.empty()) line += ". " + text::Mod(("gauge_" + std::to_string(st)).c_str());
    }
    LOG("show: %s '%s'", cls.c_str(), line.c_str());
    // The chapter is over: nothing the player was walking to or searching for exists any more (06CA, 2026-11-29: a
    // search for Hank's photo kept walking and steering through the flowchart and into the next chapter's load).
    if (cls.rfind("MENU_FLOWCHART", 0) == 0 && (autowalk::Active() || prompts::Searching() || facing::Steering())) {
        LOG("show: chapter end; stopping the walk / search");
        prompts::CancelSearch();
        autowalk::Cancel(true);
        facing::CancelSteer();
    }
    static int dumps = 0;
    if (dumps++ < 15) gfx::DumpTree(scr, 8);
    if (!line.empty()) speech::SayEvent(line);
}

// A QD menu component, read by structure (verified on MenuButton_v2, PrivacyButton, MenuChoicesList_v2,
// 2026-11-25): the label is a QDText added directly to the component, so its TextField sits at depth 2; it can be
// transparent while focused (first-boot text language), so its alpha is ignored. Everything deeper is the value
// (choice texts, slider value) and counts only at full opacity: a choice list draws the selected entry at 1, its
// neighbours at 0.7 / 0.2, and every QDText has a back copy at 0.1; the decorations ("zigouigouis") are at 0.2.
struct ComponentText {
    std::string label;
    std::string value;
    std::string Line() const { return label.empty() ? value : value.empty() ? label : label + ", " + value; }
};

ComponentText ReadComponent(const gfx::Value& c) {
    ComponentText r;
    std::vector<std::string> labels, values;
    for (auto& it : gfx::CollectTextItems(c)) {
        if (!it.visible) continue;
        auto& dst = it.depth <= 2 ? labels : values;
        if (it.depth > 2 && it.alpha < 0.9) continue;
        if (!dst.empty() && dst.back() == it.text) continue;
        dst.push_back(it.text);
    }
    r.label = Join(labels, ", ");
    r.value = Join(values, ", ");
    return r;
}

// CyberLife survey answers (SurveyAnswersList, MENU_SURVEY_TADIDAS): every answer is drawn at full opacity and the
// selected one differs only by colour; the list's public getSelectedIndex() names it. "NO, 2 of 3".
bool ReadSurveyAnswers(const gfx::Value& c, ComponentText& out) {
    if (ClassName(c) != "SurveyAnswersList") return false;
    std::vector<std::string> answers;
    for (auto& it : gfx::CollectTextItems(c)) {
        if (!it.visible || it.alpha < 0.9) continue;
        if (!answers.empty() && answers.back() == it.text) continue;
        answers.push_back(it.text);
    }
    gfx::Value r;
    if (answers.empty() || !gfx::Invoke(c, "getSelectedIndex", &r)) return false;
    int i = int(gfx::ToNumber(r, -1));
    if (i < 0 || i >= int(answers.size())) return false;
    out.label.clear();
    out.value = text::Clean(answers[i]) + ", " +
                text::Format("n_of_m", std::to_string(i + 1), std::to_string(answers.size()));
    return true;
}

// Survey results (SurveyResultItem, one card per question, verified tree 2026-11-28): children in display order are
// a decoration triangle (read-outs "D BKN / 4.2"), the question, its counter "1/10", the legend "WORLD ANSWERS"
// (alpha 0.25), one AnswerData per answer (number, "%", label; "-" without percent when offline), the legend
// "YOUR ANSWER" and the player's answer (empty if unanswered). Read as
// "1 of 10. <question>. YOUR ANSWER: NO. WORLD ANSWERS: YES 52 %, NO 27 %, DON'T KNOW 21 %".
bool ReadSurveyResult(const gfx::Value& c, ComponentText& out) {
    if (ClassName(c) != "SurveyResultItem") return false;
    std::string question, counter;
    std::vector<std::string> before, after, world;
    int n = int(gfx::GetNumber(c, "numChildren", 0));
    for (int i = 0; i < n && i < 64; ++i) {
        gfx::Value idx(i), child;
        if (!gfx::Invoke(c, "getChildAt", &child, &idx, 1) || !gfx::IsObject(child)) continue;
        if (!gfx::GetBool(child, "visible", true)) continue;
        std::vector<std::string> t;
        for (auto& it : gfx::CollectTextItems(child)) {
            if (!it.visible) continue;
            std::string s = text::Clean(it.text);
            if (s.empty() || (!t.empty() && t.back() == s)) continue;
            t.push_back(s);
        }
        if (t.empty()) continue;
        if (ClassName(child) == "AnswerData") {
            // number, "%", label; offline: "-", label
            std::string label = t.back(), num = t.size() >= 2 ? t[0] : "";
            bool pct = t.size() >= 3 && t[1] == "%";
            world.push_back(pct ? label + " " + num + " %" : label);
            continue;
        }
        if (t.size() != 1) continue;  // decorations
        const std::string& s = t[0];
        if (counter.empty() && Counter(s) != s) counter = Counter(s);
        else if (question.empty()) question = s;
        else (world.empty() ? before : after).push_back(s);
    }
    if (question.empty()) return false;
    std::vector<std::string> parts;
    if (!counter.empty()) parts.push_back(counter);
    parts.push_back(question);
    if (after.size() >= 2) parts.push_back(after[0] + ": " + after[1]);  // YOUR ANSWER: …
    std::string w = Join(world, ", ");
    if (!w.empty()) parts.push_back(before.empty() ? w : before[0] + ": " + w);
    out.label = Join(parts, ". ");
    out.value.clear();
    return true;
}

ComponentText ReadAnyComponent(const gfx::Value& c) {
    ComponentText t;
    if (ReadSurveyAnswers(c, t) || ReadSurveyResult(c, t)) return t;
    return ReadComponent(c);
}

// After a value change: the value only.
void ReadValue() {
    const gfx::Value& c = *g_value.obj;
    ComponentText t = ReadAnyComponent(c);
    std::string full = t.Line();
    LOG("value: '%s'", full.c_str());
    if (full == g_lastFocusText) return;  // nothing changed (end of a non-wrapping list)
    g_lastFocusText = full;
    g_lastFocusTick = GetTickCount();
    if (!t.value.empty()) speech::Say(t.value);
    ScheduleDescription(c, g_value.movie);
}

void SpeakFocus(const gfx::Value& c, void* movie) {
    std::string cls = ClassName(c);
    std::string line = gfx::IsMenuComponent(c) ? ReadAnyComponent(c).Line() : Join(gfx::CollectTexts(c), ", ");
    static int dumps = 0;
    if (dumps++ < 40) gfx::DumpTree(c);
    LOG("focus: %s '%s'", cls.c_str(), line.c_str());
    // Flowchart checkpoints: "Flowchart Component of type checkpoint - Var: 06MA_start (ID: 1)".
    if (size_t v = cls.find("of type checkpoint - Var: "); v != std::string::npos) {
        std::string var = cls.substr(v + 26);
        var = var.substr(0, var.find(' '));
        if (!var.empty()) scenes::NoteCheckpoint(var);
    } else if (cls.rfind("MenuMain", 0) == 0) {
        scenes::NoteCheckpoint("");  // back on the main menu: a checkpoint browsed in chapter select was not loaded
    }
    DWORD now = GetTickCount();
    bool same = c.data == g_lastFocusObj && line == g_lastFocusText && now - g_lastFocusTick < 1000;
    g_lastFocusObj = c.data;
    g_lastFocusText = line;
    g_lastFocusTick = now;
    if (!line.empty() && !same) speech::Say(line);
    ScheduleDescription(c, movie);
}

// The component of a screen that currently has the QD focus (its public getter "focused" is true). A screen's first
// focus is often set while it is still hidden, before QDF_show, and is then never reported again.
bool SpeakFocusedIn(const gfx::Value& node, void* movie, int depth, int& budget) {
    if (--budget < 0 || depth > 12) return false;
    if (depth > 0 && !gfx::GetBool(node, "visible", true)) return false;
    gfx::Value f;
    if (gfx::GetMember(node, "focused", &f) && gfx::KindOf(f) == gfx::kBool) {
        if (!f.b) return false;
        SpeakFocus(node, movie);
        return true;
    }
    int n = int(gfx::GetNumber(node, "numChildren", 0));
    for (int i = 0; i < n && i < 500; ++i) {
        gfx::Value idx(i), child;
        if (gfx::Invoke(node, "getChildAt", &child, &idx, 1) && gfx::IsObject(child) &&
            SpeakFocusedIn(child, movie, depth + 1, budget))
            return true;
    }
    return false;
}

// Speaks the newest shown report; keeps hidden ones until they age out. Returns true while reports are waiting.
// Movie affinity (uiframe::Current): only this movie's reports are examined, in its own frame. A newer report of
// another movie, younger than 1 s, is examined first (in that movie's frame): the newest shown report still wins.
bool ProcessFocus(void* cur) {
    int shown = -1;
    for (int i = int(g_focusQ.size()) - 1; i >= 0; --i) {
        if (g_focusQ[i].movie != cur) {
            if (g_focusQ[i].Age() < 1000) break;
            continue;
        }
        if (g_show && g_show.movie == g_focusQ[i].movie) continue;  // the screen's own text first
        if (gfx::IsShown(*g_focusQ[i].obj)) { shown = i; break; }
    }
    if (shown >= 0) {
        SpeakFocus(*g_focusQ[shown].obj, g_focusQ[shown].movie);
        g_focusQ.erase(g_focusQ.begin(), g_focusQ.begin() + shown + 1);
    }
    for (size_t i = 0; i < g_focusQ.size();) {
        if (g_focusQ[i].Age() >= kFocusMaxWaitMs) {
            LOG("focus dropped (never shown), movie %p", g_focusQ[i].movie);
            g_focusQ.erase(g_focusQ.begin() + i);
        } else {
            ++i;
        }
    }
    return shown >= 0;
}

// Forget everything held for movies destroyed since it was taken (see uiframe::Generation).
void DropStale() {
    for (Pending* p : {&g_show, &g_value, &g_desc, &g_pwPage, &g_pwScan})
        if (p->Stale()) p->Clear();
    auto purge = [](std::vector<Pending>& v) {
        for (size_t i = 0; i < v.size();) {
            if (v[i].Stale()) {
                v[i].Clear();
                v.erase(v.begin() + i);
            } else {
                ++i;
            }
        }
    };
    purge(g_focusQ);
    purge(g_showQ);
    for (auto it = g_watch.begin(); it != g_watch.end();) {
        if (it->second.Stale()) {
            it->second.Clear();
            g_snap.erase(it->first);
            g_movieClass.erase(it->first);
            it = g_watch.erase(it);
        } else {
            ++it;
        }
    }
}

// ---- Police terminal (POLICEWORKS_INTERFACE_01: Connor's "deviancy files", 03C). One MainDisplay page per case
// file; the stick / mouse wheel pages through them (MainDisplay.show on each change, show(true) for every page at
// once during the final scan animation). A page's _container children, in order (MainDisplay.as): image, logo, logo
// text, "CASE", "FILE", 11 labels (reference, victim, status, reporting officer, involving android, assigned to,
// agency name, QIR number, case number, offense date, report date), the 11 values in the same order, the details
// text and the photo label ("MISSING" / "SUSPECT" / "DESTROYED"). Values are typed out letter by letter.

// First display object of class `cls` under node (depth first).
bool FindByClass(const gfx::Value& node, const char* cls, gfx::Value* out, int depth, int& budget) {
    if (--budget < 0 || depth > 8) return false;
    int n = int(gfx::GetNumber(node, "numChildren", 0));
    for (int i = 0; i < n && i < 200; ++i) {
        gfx::Value idx(i), child;
        if (!gfx::Invoke(node, "getChildAt", &child, &idx, 1) || !gfx::IsObject(child)) continue;
        if (ClassName(child) == cls) {
            out->CopyFrom(child);
            return true;
        }
        if (FindByClass(child, cls, out, depth + 1, budget)) return true;
    }
    return false;
}

void OnPwPage(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 1 || !gfx::IsObject(a[0])) return;
    if (n >= 2 && gfx::ToBool(a[1], false)) return;  // show(true): the scan-all animation shows every page
    g_pwPage.Set(a[0], movie);
}

void ReadPwPage() {
    const gfx::Value& page = *g_pwPage.obj;
    gfx::Value idx0(0), box;
    if (!gfx::Invoke(page, "getChildAt", &box, &idx0, 1) || !gfx::IsObject(box)) return;
    int n = int(gfx::GetNumber(box, "numChildren", 0));
    std::vector<std::string> t;
    for (int i = 0; i < n && i < 64; ++i) {
        gfx::Value idx(i), child;
        std::string s;
        if (gfx::Invoke(box, "getChildAt", &child, &idx, 1) && gfx::IsObject(child)) {
            std::vector<std::string> parts;
            for (auto& it : gfx::CollectTextItems(child)) {
                std::string c = text::Clean(it.text);
                if (!c.empty() && (parts.empty() || parts.back() != c)) parts.push_back(c);
            }
            s = Join(parts, " ");
        }
        t.push_back(s);
    }
    std::vector<std::string> out;
    if (n >= 27) {
        const int lab = n - 24, val = n - 13;
        std::string file = t[n - 25];
        gfx::Value root, list;
        int budget = 400;
        if (!file.empty() && gfx::GetMember(page, "root", &root) && gfx::IsObject(root) &&
            FindByClass(root, "ScrollBarList", &list, 0, budget)) {
            gfx::Value sel;
            int count = int(gfx::GetNumber(list, "count", 0));
            if (gfx::Invoke(list, "getSelected", &sel) && count > 0)
                file += " " + text::NofM(int(gfx::ToNumber(sel, 0)) + 1, count);
        }
        if (!file.empty()) out.push_back(file);
        if (!t[n - 1].empty()) out.push_back(t[n - 1]);  // MISSING / SUSPECT / DESTROYED
        auto field = [&](int k) {
            if (!t[val + k].empty()) out.push_back(t[lab + k].empty() ? t[val + k] : t[lab + k] + ": " + t[val + k]);
        };
        for (int k : {0, 1, 2, 5, 3, 4}) field(k);  // reference, victim, status, assigned to, officer, android
        if (!t[n - 2].empty()) out.push_back(t[n - 2]);
        for (int k = 6; k <= 10; ++k) field(k);  // agency, numbers, dates (drawn faint)
    } else {
        for (auto& s : t)
            if (!s.empty()) out.push_back(s);
    }
    std::string line = Join(out, ". ");
    LOG("policeworks page (%d children): '%s'", n, line.c_str());
    if (!line.empty()) speech::SayEvent(line);
}

// The "scan all files" entry (UpdatableListEntry) appears once 4 files were visited: hold the shown key.
void OnPwScanAll(void* movie, const gfx::Value* a, unsigned n) {
    if (n >= 1 && gfx::IsObject(a[0])) g_pwScan.Set(a[0], movie);
}

void ReadPwScanAll() {
    std::vector<std::string> texts, keys;
    for (auto& it : gfx::CollectTextItems(*g_pwScan.obj)) {
        std::string c = text::Clean(it.text);
        if (c.empty() || std::find(texts.begin(), texts.end(), c) != texts.end() ||
            std::find(keys.begin(), keys.end(), c) != keys.end())
            continue;
        (c.size() <= 6 && c.find(' ') == std::string::npos ? keys : texts).push_back(c);
    }
    std::string line = Join(texts, ". ");
    if (!keys.empty()) line += ", " + text::Format("in_hold", keys.back());
    LOG("policeworks scan-all: '%s'", line.c_str());
    if (!line.empty()) speech::SayEvent(line);
}

// Objectives the game set while its list was hidden (game/objectives.h): said once translated (loc lookups are
// asynchronous), unless the list already said them.
struct PendingObjective {
    std::string key;
    DWORD since;
};
std::vector<PendingObjective> g_objPending;

void ProcessObjectives() {
    for (auto& k : objectives::TakeChanged()) {
        loc::Prefetch(k);
        g_objPending.push_back({k, GetTickCount()});
    }
    for (auto it = g_objPending.begin(); it != g_objPending.end();) {
        bool isKey = !it->key.empty() && (it->key[0] == '$' || it->key.find(' ') == std::string::npos);
        std::string raw = isKey ? loc::Translate(it->key) : it->key;
        // An objective's <QD_BR> is a visual line break inside one phrase ("CONSIGUE ALGO DE DESAYUNAR<QD_BR>PARA
        // ALICE"), not a sentence end.
        for (const char* br : {"<QD_BR>", "<Q_BR>", "<BR>"})
            for (size_t p = raw.find(br); p != std::string::npos; p = raw.find(br, p)) raw.replace(p, strlen(br), " ");
        std::string t = text::Clean(raw);
        if (t.empty()) {
            if (GetTickCount() - it->since > 3000) {
                LOG("objectives: no text for '%s'", it->key.c_str());
                it = g_objPending.erase(it);
            } else {
                ++it;
            }
            continue;
        }
        uint64_t h = scenes::Hash(t);
        if (h && !g_heardObjectives.count(h)) {
            g_heardObjectives.insert(h);
            g_objSaidAt[h] = GetTickCount();
            LOG("objectives: '%s' -> '%s'", it->key.c_str(), t.c_str());
            speech::SayEvent(t);
        }
        it = g_objPending.erase(it);
    }
}

// Movie affinity (uiframe::Current): each held object is read only in its own movie's frame.
void Frame(void* cur) {
    DropStale();
    ProcessObjectives();
    if (g_pwPage && g_pwPage.movie == cur && g_pwPage.Age() >= 1300) {
        ReadPwPage();
        g_pwPage.Clear();
    }
    if (g_pwScan && g_pwScan.movie == cur && g_pwScan.Age() >= 1500) {
        ReadPwScanAll();
        g_pwScan.Clear();
    }
    if (g_show && g_show.movie == cur && g_show.Age() >= kShowDelayMs) {
        ReadShow();
        int budget = 1500;
        bool queued = false;  // a focus report from this screen that is already visible will speak itself
        for (auto& f : g_focusQ)
            if (f.movie == g_show.movie && gfx::IsShown(*f.obj)) queued = true;
        if (!queued) SpeakFocusedIn(*g_show.obj, g_show.movie, 0, budget);
        g_show.Clear();
        if (!g_showQ.empty()) {
            g_show = std::move(g_showQ.front());
            g_showQ.erase(g_showQ.begin());
        }
    }
    bool spoke = !g_focusQ.empty() && ProcessFocus(cur);
    if (g_value && g_value.movie == cur && !spoke) {
        ReadValue();
        g_value.Clear();
    }
    // Titles type themselves out (MenuBigTitle.show -> QDText.launchTypeWrite): a long one was read cut ("Detroit
    // Acce", the mod's own options page, 2026-12-02). Read once two reads 150 ms apart agree (at most 2.5 s).
    static std::vector<std::string> descPrev;
    static DWORD descNext = 0;
    if (g_desc && g_desc.movie == cur && !g_show && g_desc.Age() >= kDescDelayMs && GetTickCount() >= descNext) {
        auto texts = ScreenTexts(*g_desc.obj, false);
        if (texts != descPrev && g_desc.Age() < 2500) {
            descPrev = std::move(texts);
            descNext = GetTickCount() + 150;
        } else {
            ReadDescription();
            g_desc.Clear();
            descPrev.clear();
            descNext = 0;
        }
    }
    if (!g_watch.empty()) ProcessWatch(cur);
}

}  // namespace

namespace {
// Chapter-end flowchart: the nodes lit up one by one (100 ms apart), read together once the animation pauses.
std::mutex g_fcMu;
std::vector<std::string> g_fcNodes;  // g_fcMu
DWORD g_fcAt = 0;                    // g_fcMu
bool g_fcTimer = false;              // g_fcMu

// A node's label is a loc key (AbstractFlowchartComponent.getLabel(), "$MENU_FLOWCHART_…"): its text fields are
// still hidden while it lights up. Stored as "$KEY" and translated when spoken (the lookup is asynchronous).
void OnFlowNode(void*, const gfx::Value* a, unsigned n) {
    if (n < 3 || !gfx::IsObject(a[2])) return;
    std::string label;
    gfx::Value res;
    if (gfx::Invoke(a[2], "getLabel", &res)) label = gfx::ToString(res);
    if (!label.empty() && label[0] == '$') label.erase(0, 1);
    if (!label.empty()) {
        loc::Prefetch(label);
        label = "$" + label;
    } else {
        for (auto& t : gfx::CollectTexts(a[2])) {
            std::string c = text::Clean(t);
            if (!c.empty() && label.find(c) == std::string::npos) label += label.empty() ? c : ". " + c;
        }
    }
    LOG("flowchart: node lit '%s'", label.c_str());
    if (label.empty()) return;
    std::lock_guard lk(g_fcMu);
    if (std::find(g_fcNodes.begin(), g_fcNodes.end(), label) == g_fcNodes.end()) g_fcNodes.push_back(label);
    g_fcAt = GetTickCount();
    if (g_fcTimer) return;
    g_fcTimer = true;
    std::thread([] {
        for (;;) {
            Sleep(300);
            std::vector<std::string> nodes;
            {
                std::lock_guard lk(g_fcMu);
                if (GetTickCount() - g_fcAt < 1500) continue;
                nodes.swap(g_fcNodes);
                g_fcTimer = false;
            }
            // Translations resolve on the game's next AS3 call: wait for them a little.
            std::string list;
            size_t said = 0;
            for (int tries = 0; tries < 12; ++tries) {
                list.clear();
                said = 0;
                bool pending = false;
                for (auto& s : nodes) {
                    std::string t = s;
                    if (!t.empty() && t[0] == '$') {
                        // A node label's line breaks are layout ("EN LA<QD_BR>LAVANDERÍA"), not sentence ends.
                        std::string raw = loc::Translate(t.substr(1));
                        for (const char* br : {"<QD_BR>", "<BR>", "<Q_BR>"})
                            for (size_t p; (p = raw.find(br)) != std::string::npos;) raw.replace(p, strlen(br), " ");
                        t = text::Clean(raw);
                        pending = pending || t.empty();
                    }
                    if (t.empty()) continue;
                    list += (list.empty() ? "" : ". ") + t;
                    ++said;
                }
                if (!pending) break;
                Sleep(250);
            }
            if (!said) return;
            nodes.resize(said);
            std::string line = text::Plural("flow_unlocked", int(nodes.size()), list);
            history::Add(history::kEvents, line);
            speech::SayEvent(line);
            return;
        }
    }).detach();
}
}  // namespace

void ReviewObjectives() { ReviewObjectivesImpl(); }

bool MenuOpen() {
    std::lock_guard lk(g_menuMu);
    // The key that closes a menu (Enter on OPCIONES hides the pause menu before the options show; Enter on REANUDAR)
    // is still down when the menu is gone: keep the gameplay keys off for a moment (seen 2026-11-27: a look-around
    // sweep started from the pause menu).
    return !g_openMenus.empty() || (g_menuClosedAt && GetTickCount() - g_menuClosedAt < 700);
}

void Init() {
    as3::On("DBHA_focus", OnFocus);
    as3::On("DBHA_show", OnShow);
    as3::On("DBHA_value", OnValue);
    as3::On("DBHA_popup", OnShow);
    as3::On("DBHA_pwpage", OnPwPage);
    as3::On("DBHA_pwscan", OnPwScanAll);
    as3::On("DBHA_trace", OnTrace);
    as3::On("DBHA_fcnode", OnFlowNode);
  // QDPopup.show: title + message, then its first button gets focus
    uiframe::On(Frame);
    loc::Prefetch("GUI_ACTION_EXIT");  // the timelines' exit label (SpeakNewTexts drops it)
}

}  // namespace dbha::screens
