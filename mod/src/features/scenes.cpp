#include "features/scenes.h"

#include "features/control.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "core/history.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "features/scanner.h"
#include "features/analysis.h"
#include "features/assists.h"
#include "features/preconstruct.h"
#include "features/prompts.h"
#include "features/screens.h"
#include "features/trail.h"
#include "game/as3bridge.h"
#include "game/gfx.h"
#include "game/sequences.h"

namespace dbha::scenes {
namespace {

std::mutex g_mu;
struct Anchor {
    std::string key, scope;  // scope: chapter code the anchor is limited to ("" = any)
};
std::multimap<uint64_t, Anchor> g_anchors;  // text hash -> description key
std::map<std::string, std::string> g_desc;  // key -> description (current language, ENG fallback)
std::string g_descLang;
std::set<std::string> g_fired;  // keys described since the last load
// Keys described while a level loads (between the flowchart states and the loading bar's hide): the load's own
// sequences (05M CONTINUAR replays sShowL2Tuto then, and again at every clue hint) stay described after it.
std::set<std::string> g_loadFired;
bool g_loading = false;
bool g_listing = false;          // the text being observed lists several objectives (g_mu)
std::set<std::string> g_seen;   // anchor keys whose text appeared since the last load (with a description or not)
std::string g_chapter, g_pendingChapter;
// The last flowchart state reached in the loading chapter ("continueTrail"): a checkpoint inside the chapter.
std::string g_pendingState;
// The checkpoint focused in the chapter menu's flowchart since its states were sent ("06MA_start"). The states
// only say how far the story went (a finished chapter's last state), not which checkpoint the player loads.
std::string g_chosenCheckpoint;
std::set<std::string> g_seqLogged;  // sequence/movie pairs logged since the last load (authoring list)

std::vector<std::string> ReadLines(const std::wstring& path) {
    std::vector<std::string> out;
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return out;
    char buf[8192];
    while (fgets(buf, sizeof buf, f)) {
        std::string l = buf;
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        if (l.size() >= 3 && (unsigned char)l[0] == 0xef) l = l.substr(3);  // BOM
        if (!l.empty() && l[0] != '#') out.push_back(l);
    }
    fclose(f);
    return out;
}

void LoadDescriptions(std::map<std::string, std::string>& into, const std::string& lang) {
    for (auto& l : ReadLines(log::Dir() + L"scenes\\" + log::Wide(lang) + L".txt")) {
        size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        std::string k = l.substr(0, eq), v = l.substr(eq + 1);
        while (!k.empty() && k.back() == ' ') k.pop_back();
        while (!v.empty() && v[0] == ' ') v.erase(0, 1);
        if (!k.empty() && !v.empty()) into[k] = v;
    }
}

void EnsureLoaded() {  // g_mu held
    const std::string& lang = text::Language();
    if (g_descLang == lang) return;
    g_descLang = lang;
    g_desc.clear();
    LoadDescriptions(g_desc, "ENG");
    if (lang != "ENG") LoadDescriptions(g_desc, lang);  // overrides the English entries it translates
    if (g_anchors.empty()) {
        // Objective texts (THOUGHTS_* keys) first: anchors.txt rows for the same text add the description key.
        for (auto& l : ReadLines(log::Dir() + L"scenes\\objectives.txt")) {
            size_t sp = l.find(' ');
            if (sp != std::string::npos)
                g_anchors.emplace(strtoull(l.substr(0, sp).c_str(), nullptr, 16), Anchor{l.substr(sp + 1), ""});
        }
        for (auto& l : ReadLines(log::Dir() + L"scenes\\anchors.txt")) {
            size_t sp = l.find(' ');
            if (sp == std::string::npos) continue;
            Anchor a;
            size_t sp2 = l.find(' ', sp + 1);
            a.key = l.substr(sp + 1, sp2 == std::string::npos ? std::string::npos : sp2 - sp - 1);
            if (sp2 != std::string::npos) a.scope = l.substr(sp2 + 1);
            g_anchors.emplace(strtoull(l.substr(0, sp).c_str(), nullptr, 16), std::move(a));
        }
    }
    LOG("scenes: %zu anchors, %zu descriptions (%s)", g_anchors.size(), g_desc.size(), lang.c_str());
}

// A description may have variants "KEY|AFTER": used instead when AFTER's text appeared earlier since the load (the
// game reuses lines across branches: Todd's last lines close both the time-out and the failed-escape endings of 02K,
// over different pictures).
void Fire(const std::string& key, const char* why) {
    std::string d, variant;
    {
        std::lock_guard lk(g_mu);
        EnsureLoaded();
        bool first = g_seen.insert(key).second;
        // A new objective: the scanner looks for the thing it names nearby (on the mod thread). Hinted ones each time
        // they show (05M "PISTA ACTUALIZADA" follows every graffiti: the next one is named each time).
        // In an objective summary (several objectives in one text) only the ones never seen before are new
        // (06MA: "BUSCA A LUCY. EXPLORA JERICHO" arrives as one text).
        if (key.rfind("THOUGHTS_", 0) == 0 && (first || (!g_listing && scanner::HasHint(key))))
            scanner::QueueObjective(key);
        if (key.rfind("THOUGHTS_", 0) == 0) {
            analysis::NoteThought(key);
            preconstruct::NoteThought(key);
        }
        if (g_fired.count(key)) return;
        auto it = g_desc.find(key);
        for (auto v = g_desc.lower_bound(key + "|"); v != g_desc.end() && v->first.rfind(key + "|", 0) == 0; ++v)
            if (g_seen.count(v->first.substr(key.size() + 1))) {
                d = v->second;
                variant = v->first;
            }
        if (d.empty()) {
            if (it == g_desc.end()) return;
            d = it->second;
        }
        g_fired.insert(key);
        if (g_loading) g_loadFired.insert(key);
    }
    if (!variant.empty()) LOG("scenes: variant %s", variant.c_str());
    LOG("scenes: %s %s", why, key.c_str());
    history::Add(history::kDescriptions, d);
    speech::SayEvent(d);
}

// The chapter title: the opening description's first sentence ("On the Run. Room 28..."; CJK end it with a full-width
// stop and no space: "逃亡。モーテルの…", which ". " missed, so a resume spoke the whole opening, 2026-11-29).
std::string TitleOf(const std::string& d) {
    size_t cut = d.size();
    for (const char* stop : {". ", "\xE3\x80\x82", "\xEF\xBC\x8E"}) {
        size_t i = d.find(stop);
        if (i != std::string::npos) cut = std::min(cut, i);
    }
    return d.substr(0, cut);
}

// A chapter loaded at its start: its opening description ("@05M"). Loaded at a checkpoint further on (the last
// reached flowchart state is not "start"): "@05M:<state>" describes where the player resumes; without one, only the
// chapter's title (the opening description's first sentence) - the opening scene is long past. Chapters with
// alternative openings (04K: startInMotel / startParkingLot / startInSquat) describe each as "@04K:<state>".
void FireChapter(const std::string& ch) {
    std::string state, title;
    bool hasResume = false;
    {
        std::lock_guard lk(g_mu);
        EnsureLoaded();
        state = g_pendingState;
        g_pendingState.clear();
        // Chapter select: the checkpoint the player picked, not the chapter's last reached state (06MA replayed
        // from its start said only its title, 2026-11-29).
        if (g_chosenCheckpoint.rfind(ch + "_", 0) == 0) state = g_chosenCheckpoint.substr(ch.size() + 1);
        g_chosenCheckpoint.clear();
        if (state.empty() || state == "start") {
            title.clear();
        } else {
            hasResume = g_desc.count("@" + ch + ":" + state) != 0;
            auto it = g_desc.find("@" + ch);
            if (it != g_desc.end()) title = TitleOf(it->second);
        }
    }
    if (state.empty() || state == "start") return Fire("@" + ch, "chapter");
    LOG("scenes: chapter %s resumed at state %s", ch.c_str(), state.c_str());
    {
        std::lock_guard lk(g_mu);
        g_fired.insert("@" + ch);  // the opening description belongs to the chapter's start
    }
    if (hasResume) {
        if (!title.empty()) speech::SayEvent(title);
        return Fire("@" + ch + ":" + state, "resume");
    }
    if (!title.empty()) {
        history::Add(history::kDescriptions, title);
        speech::SayEvent(title);
    }
}

uint32_t NextCp(const std::string& s, size_t& i) {
    unsigned char c = (unsigned char)s[i++];
    if (c < 0x80) return c;
    int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    uint32_t cp = c & (0x3f >> n);
    for (int k = 0; k < n && i < s.size(); ++k) cp = (cp << 6) | ((unsigned char)s[i++] & 0x3f);
    return cp;
}

// Chapter from the flowchart state names the game sends while a level loads ({01KB_start=2 01KB_talkAlice01=0 …}):
void OnTrace(void*, const gfx::Value* a, unsigned n) {
    if (n < 2) return;
    std::string tag = gfx::ToString(a[1]);
    if (tag == "MAIN_MENU_FLOWCHART.QDF_initAllStates" && n >= 3 && gfx::IsObject(a[2])) {
        std::map<std::string, int> count, reached;
        std::vector<std::pair<std::string, bool>> states;  // in the object's order = story order
        gfx::VisitMembers(a[2], [&](const char* name, const gfx::Value& v) {
            std::string s = name;
            size_t us = s.find('_');
            if (us == std::string::npos || us < 3 || us > 6) return;
            std::string p = s.substr(0, us);
            ++count[p];
            bool r = gfx::ToNumber(v, 0) > 0;
            if (r) ++reached[p];
            states.emplace_back(s, r);
        });
        // One level's flowchart holds its sub-chapters (01KA_… and 01KB_… in Todd's house): the current one is the
        // last (in story order = code order) with a reached state; else the most frequent prefix.
        std::string ch;
        for (auto& [p, k] : reached)
            if (k > 0) ch = p;  // std::map: ascending
        if (ch.empty()) {
            int c = 0;
            for (auto& [p, k] : count)
                if (k > c) ch = p, c = k;
        }
        // Optional branches (magazines, dead androids) are listed after or between the main states: the last
        // reached state is where the checkpoint is.
        std::string last;
        for (auto& [name, r] : states)
            if (r && name.rfind(ch + "_", 0) == 0) last = name.substr(ch.size() + 1);
        bool fresh;
        {
            std::lock_guard lk(g_mu);
            g_pendingChapter = ch;
            g_pendingState = last;
            // The chosen checkpoint survives these states: a checkpoint load sends the save's whole flowchart too
            // (06CB "ABANDONA" resumed at endMissionFailedBeforeWarehouse, 2026-12-01). A checkpoint browsed and left
            // is forgotten when the main menu takes the focus again (NoteCheckpoint("") from screens), so
            // CONTINUAR still describes the save's own state.
            g_loading = true;
            g_loadFired.clear();
            fresh = !ch.empty() && ch != g_chapter;
        }
        // A chapter that follows another streams in without a loading bar (01KB -> 01MB, 2026-11-27): announce it
        // after its scene card. A level loaded from the menu fires at the loading bar's hide instead.
        if (fresh) {
            std::thread([ch] {
                Sleep(6000);
                // The flowchart menu (chapter select, chapter end) sends the same states: no chapter started then; a
                // level loaded from it is announced at the loading bar's hide.
                if (screens::MenuOpen()) return;
                {
                    std::lock_guard lk(g_mu);
                    if (g_chapter == ch || g_pendingChapter != ch) return;  // the loading bar path handled it
                    g_chapter = ch;
                    g_pendingChapter.clear();
                    g_fired = std::move(g_loadFired);
                    g_loadFired.clear();
                    g_loading = false;
                    g_seen.clear();
                    g_seqLogged.clear();
                }
                LOG("scenes: chapter %s started", ch.c_str());
                control::LevelLoaded();
                trail::Reset();
                FireChapter(ch);
            }).detach();
        }
    } else if (tag == "GLOBAL_LOADING_BARPMU.QDF_OnInitialize") {
        sequences::ClearPlaying();  // a load starts: the old level's clips go without StopMovie
    } else if (tag == "GLOBAL_LOADING_BARPMU.QDF_hide") {
        std::string ch;
        {
            std::lock_guard lk(g_mu);
            ch = g_pendingChapter;
            g_pendingChapter.clear();
            if (ch.empty()) return;
            g_chapter = ch;
            // A load replays the scene: its descriptions apply again (except those the load itself just fired).
            g_fired = std::move(g_loadFired);
            g_loadFired.clear();
            g_loading = false;
            g_seen.clear();
            g_seqLogged.clear();
        }
        LOG("scenes: chapter %s loaded", ch.c_str());
        control::LevelLoaded();
        trail::Reset();
        FireChapter(ch);
    } else if (tag == "GLOBAL_SUBTITLES_01.QDF_createText" && n >= 3 && gfx::IsObject(a[2])) {
        Observe(gfx::GetString(a[2], "txtInput"));
    }
}

// Cinematic sequences (game/sequences.h): a description keyed "SEQ:<sequence>" fires when any clip of that sequence
// starts, "SEQ:<sequence>/<movie>" when that clip starts, and "SEQ:<prefix>*" for every sequence whose name starts
// with the prefix. Each distinct sequence/clip is logged once per load ("scenes: sequence …"): the authoring list of
// what the chapter plays, wordless cinematics included (tools/playtest/capture.py takes a screenshot at each).
void PollSequences() {
    for (;;) {
        Sleep(100);
        for (auto& e : sequences::TakeStarted()) {
            std::string seqKey = "SEQ:" + e.sequence, clipKey = seqKey + "/" + e.movie;
            std::vector<std::string> keys{clipKey, seqKey};
            {
                std::lock_guard lk(g_mu);
                EnsureLoaded();
                if (g_seqLogged.insert(clipKey).second) LOG("scenes: sequence %s/%s", e.sequence.c_str(), e.movie.c_str());
                for (auto it = g_desc.lower_bound("SEQ:"); it != g_desc.end() && it->first.rfind("SEQ:", 0) == 0; ++it) {
                    const std::string& k = it->first;
                    if (k.size() > 5 && k.back() == '*' && seqKey.compare(0, k.size() - 1, k, 0, k.size() - 1) == 0)
                        keys.push_back(k);
                }
            }
            for (auto& k : keys) Fire(k, "sequence");
            prompts::OnSequence(e.sequence);
        }
        // Videos (TV channels, screens, full-screen videos): "VID:<file name>".
        for (auto& v : sequences::TakeVideos()) {
            if (v.empty()) continue;
            {
                std::lock_guard lk(g_mu);
                if (g_seqLogged.insert("VID:" + v).second) LOG("scenes: video %s", v.c_str());
            }
            Fire("VID:" + v, "video");
        }
    }
}

}  // namespace

uint64_t Hash(const std::string& s) {
    // Normalise: drop {…} and <…> markup, ASCII non-alphanumerics and common punctuation; lowercase ASCII, Latin-1,
    // Latin Extended-A, Greek and Cyrillic; FNV-1a 64 over the code points (4 little-endian bytes each).
    uint64_t h = 1469598103934665603ull;
    int brace = 0, angle = 0;
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = NextCp(s, i);
        if (cp == '{') { ++brace; continue; }
        if (cp == '}') { if (brace) --brace; continue; }
        if (cp == '<') { ++angle; continue; }
        if (cp == '>') { if (angle) --angle; continue; }
        if (brace || angle) continue;
        if (cp < 0x80) {
            if (cp >= 'A' && cp <= 'Z') cp += 32;
            else if (!((cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9'))) continue;
        } else if (cp <= 0xbf || (cp >= 0x2000 && cp <= 0x206f) || (cp >= 0x3000 && cp <= 0x303f) ||
                   (cp >= 0xff01 && cp <= 0xff0f) || (cp >= 0xff1a && cp <= 0xff20) || cp == 0xd7 || cp == 0xf7) {
            continue;
        } else if (cp >= 0xc0 && cp <= 0xde) {
            cp += 32;
        } else if (cp >= 0x100 && cp <= 0x17f && !(cp & 1)) {
            cp += 1;
        } else if ((cp >= 0x391 && cp <= 0x3a9) || (cp >= 0x410 && cp <= 0x42f)) {
            cp += 32;
        } else if (cp >= 0x400 && cp <= 0x40f) {
            cp += 80;
        }
        for (int b = 0; b < 4; ++b) {
            h ^= (cp >> (8 * b)) & 0xff;
            h *= 1099511628211ull;
        }
    }
    return h;
}

// Objective keys from objectives.txt have no scope, but chapters reuse texts ("CHECK ON HANK" is 03C's, 04K's and
// 06C's): a chapter objective (THOUGHTS_0301C_...) counts only in its own chapter (06CA, 2026-11-29: 03C's
// description of Hank's desk at the police station was spoken in Hank's kitchen). Chapter codes: two digits, the
// character letter, maybe a variant letter ("06CA"). Tutorials (THOUGHTS_01C_TUTO_...) are shown in any chapter.
bool ObjectiveHere(const std::string& key) {  // g_mu held
    if (key.rfind("THOUGHTS_", 0) != 0 || g_chapter.size() < 3) return true;
    size_t a = 8, b = key.find('_', a + 1);
    if (b == std::string::npos || b - a - 1 != 5) return true;
    std::string seg = key.substr(a + 1, 5);  // "0301C"
    return seg.compare(0, 2, g_chapter, 0, 2) == 0 && seg[4] == g_chapter[2];
}

void Observe(const std::string& t) {
    if (t.empty()) return;
    // The whole text, and its sentences (the HUD joins several texts with ". ").
    std::vector<std::string> parts{t};
    for (size_t start = 0;;) {
        size_t p = t.find(". ", start);
        std::string piece = t.substr(start, p == std::string::npos ? std::string::npos : p - start);
        if (piece.size() > 2 && piece.size() != t.size()) parts.push_back(piece);
        if (p == std::string::npos) break;
        start = p + 2;
    }
    std::vector<std::string> keys;
    {
        std::lock_guard lk(g_mu);
        EnsureLoaded();
        if (g_anchors.empty()) return;
        int objectiveParts = 0;
        for (auto& p : parts) {
            auto [b, e] = g_anchors.equal_range(Hash(p));
            bool objective = false;
            for (auto it = b; it != e; ++it)
                if ((it->second.scope.empty() && ObjectiveHere(it->second.key)) || it->second.scope == g_chapter) {
                    keys.push_back(it->second.key);
                    objective = objective || it->second.key.rfind("THOUGHTS_", 0) == 0;
                }
            if (objective && &p != &parts[0]) ++objectiveParts;  // parts[0] is the whole text
        }
        // Several objectives in one text: the objective summary, not a new goal.
        g_listing = objectiveParts > 1;
    }
    for (auto& k : keys) Fire(k, "text");
}

void NoteCheckpoint(const std::string& var) {
    std::lock_guard lk(g_mu);
    g_chosenCheckpoint = var;
}

std::string Text(const std::string& key) {
    std::lock_guard lk(g_mu);
    EnsureLoaded();
    auto it = g_desc.find(key);
    return it == g_desc.end() ? std::string() : it->second;
}

bool Describe(const std::string& key) {
    {
        std::lock_guard lk(g_mu);
        EnsureLoaded();
        if (g_fired.count(key) || !g_desc.count(key)) return false;
    }
    Fire(key, "described");
    return true;
}

// "USE:<sequence>[/<clip>]" (2026-12-06, 02C magazines): interactive sequences start their clip when Connor comes
// near, not when he acts ("0201C_sBedroomMagazine/Movie" started while he walked past the bedroom after Hank, and its
// close-up description was spoken 10 m from the magazines). Performing the prompt starts no new clip: the close-up is
// the cinematic camera taking over right after the player starts the interaction. So a USE: description fires then,
// for every clip still playing (started, not stopped) that it names. An idle clip keeps playing after Connor walks
// on, so when the prompt named its point ("EXAMINAR (Kitchen Baseball Bat)") only sequences named like that point
// count: another interaction near the bedroom must not speak the magazines.
bool SequenceNamesPoint(const std::string& clip, const std::string& point) {
    std::string seq = clip.substr(0, clip.find('/')), low;
    for (char c : seq) low += static_cast<char>(tolower(static_cast<unsigned char>(c)));
    int words = 0, found = 0;
    std::string w;
    auto word = [&] {
        if (w.size() >= 4) {  // "Bat", "01": too short to tell
            ++words;
            if (low.find(w.substr(0, 5)) != std::string::npos) ++found;  // "magazines" -> "magaz" in "bedroommagazine"
        }
        w.clear();
    };
    for (char c : point) {
        if (isalnum(static_cast<unsigned char>(c))) w += static_cast<char>(tolower(static_cast<unsigned char>(c)));
        else word();
    }
    word();
    return words > 0 && found >= (words < 2 ? words : 2);  // "Corridor Living Door Blood" vs "...LivingDorBlood"
}

void InteractionCamera(const std::string& point) {
    std::vector<std::string> keys;
    {
        std::lock_guard lk(g_mu);
        EnsureLoaded();
        auto first = g_desc.lower_bound("USE:");
        if (first == g_desc.end() || first->first.rfind("USE:", 0) != 0) return;
        for (auto& clip : sequences::Playing()) {
            for (std::string k : {"USE:" + clip, "USE:" + clip.substr(0, clip.find('/'))}) {
                if (!g_desc.count(k) || std::find(keys.begin(), keys.end(), k) != keys.end()) continue;
                if (!point.empty() && !SequenceNamesPoint(clip, point)) {
                    LOG("scenes: %s playing, not for '%s'", k.c_str(), point.c_str());
                    continue;
                }
                keys.push_back(k);
            }
        }
    }
    for (auto& k : keys) Fire(k, "interaction");
}

std::string Title(const std::string& description) { return TitleOf(description); }

std::string Chapter() {
    std::lock_guard lk(g_mu);
    return g_chapter;
}

void Init() {
    as3::On("DBHA_trace", OnTrace);
    speech::SetObserver([](const std::string& s) { Observe(s); });
    std::thread(PollSequences).detach();
}

}  // namespace dbha::scenes
