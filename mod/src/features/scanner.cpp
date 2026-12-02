#include "features/scanner.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cmath>
#include <map>
#include <mutex>
#include <string>
#include <set>
#include <thread>
#include <vector>

#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "features/areas.h"
#include "features/analysis.h"
#include "features/reconstruct.h"
#include "features/autowalk.h"
#include "features/facing.h"
#include "features/choices.h"
#include "features/subtitles.h"
#include "features/prompts.h"
#include "features/scenes.h"
#include "game/world.h"

namespace dbha::scanner {
namespace {

// Developer names that are not things a player perceives: weapons attached to characters, animation locators,
// ambience, vehicles in the sky, voice-only speakers.
bool Noise(const std::string& name) {
    // Script controls "SC…" (04K motel: "zSCForceCaughtMotel", "SCMotelDetection", "SCTpGps"), with or without a
    // locator prefix; case-sensitive so "Scissors" stays.
    {
        size_t s = name.rfind("sl", 0) == 0 ? 2 : name.rfind("z", 0) == 0 ? 1 : 0;
        if (name.size() > s + 2 && name.compare(s, 2, "SC") == 0 && isupper((unsigned char)name[s + 2])) return true;
    }
    std::string l = name;
    for (auto& c : l) c = char(tolower((unsigned char)c));
    if (l.rfind("local", 0) == 0 || l.rfind("npc", 0) == 0 || l.rfind("0intro", 0) == 0) return true;  // crowd / helpers
    if (l.find("wind") != std::string::npos && l.find("window") == std::string::npos) return true;  // wind FX
    static const char* kSkip[] = {"gun", "locator", "hovering", "helico", "speaker", "camera",
                                  "sound", "listener", "trigger", "dummy", "fx", "local ", "ghost", "clone",
                                  "shader", "blocker", "grid", "area", "chargeur", "hovering", "gm ", "mocap",
                                  // script switches, not places (03K street: "Activate Marketand Car Part",
                                  // "Traffic Launcher 03", "UTurn Bus Stop", "Restart Alice Follow At Exit")
                                  "activate", "launcher", "uturn", "restart", "incomming", "incoming", "callback"};
    for (const char* s : kSkip)
        if (l.find(s) != std::string::npos) return true;
    return l.size() > 2 && l.compare(l.size() - 2, 2, "vo") == 0;  // voice-only speakers ("TVSpeakerVO")
}

std::string Pretty(const std::string& raw) { return text::DevName(raw); }

// Level names the scanner never lists: dbh_access\scenes\hide.txt, one raw engine name per line ("slEWitness21"),
// or a prefix ending in '*' ("zEWitnessAndroid*"). For traps a sighted player rules out by looking (06CB: the witness
// androids that never saw the Traci, decoys among the ones that did) and trigger zones that offer nothing there.
bool Hidden(const std::string& raw) {
    static std::vector<std::string> list;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        if (FILE* f = _wfopen((log::Dir() + L"scenes\\hide.txt").c_str(), L"rb")) {
            char line[256];
            while (fgets(line, sizeof line, f)) {
                std::string l = line;
                while (!l.empty() && (unsigned char)l.back() <= ' ') l.pop_back();
                if (!l.empty() && l[0] != '#') list.push_back(l);
            }
            fclose(f);
        }
        LOG("scanner: %zu hidden names", list.size());
    }
    for (auto& h : list)
        if (h.back() == '*' ? raw.compare(0, h.size() - 1, h, 0, h.size() - 1) == 0 : raw == h) return true;
    return false;
}

std::string Direction(const world::Pose& me, const world::Vec3& to) {
    float vx = to.x - me.pos.x, vz = to.z - me.pos.z;
    float fwd = vx * me.fx + vz * me.fz;
    float right = vx * -me.fz + vz * me.fx;  // right = (-fz, fx), verified by strafing (2026-11-25)
    float deg = std::atan2(right, fwd) * 57.29578f;
    int sector = int(std::lround((deg < 0 ? deg + 360 : deg) / 45.0f)) % 8;
    char key[8];
    snprintf(key, sizeof key, "rel_%d", sector);
    return text::Mod(key);
}

struct Item {
    std::string name;
    float dist;
    world::Vec3 pos;
    int cat = 0;  // 0 places (interaction points, GPS), 1 characters, 2 objects
    std::string action;  // engine action label at this place ("GUI_ACTION_CLEAN"), if one is offered now
    int floor = 0;       // +1 above the player (another storey), -1 below
    bool zone = false;   // a script trigger zone (listed after the interaction points)
    bool hasApproach = false;  // a spot to stand on for its prompt (the script zone named after it)
    world::Vec3 approach{};
    std::vector<world::Vec3> approaches;  // every shape of those zones within 8 m, nearest first
    uintptr_t object = 0;  // characters: the engine entity (followed by WalkToSelected)
};

// The person B walks after (WalkToSelected). Mod thread.
struct Follow {
    uintptr_t object = 0;
    std::string name;
    world::Vec3 last{};   // where they were when the last walk started
    DWORD lastMove = 0;   // when they last moved on
    DWORD walkEnded = 0;  // when the last walk was seen ended
};
Follow g_follow;

// Letters and digits, lower case: "slQrCode03" -> "slqrcode03", "zQRCode03Rainbow - SHARED" -> "zqrcode03rainbowshared".
std::string Alnum(const std::string& s) {
    std::string o;
    for (char c : s)
        if (isalnum((unsigned char)c)) o += char(tolower((unsigned char)c));
    return o;
}

// Is script zone `zn` (Alnum) the one named after locator `key` (Alnum, without "sl")? Either it starts with the
// key ("zqrcode03rainbow" for "qrcode03"), or it has the key's stem and number with letters between
// ("zewitnessandroid10" for "ewitness10": 06CB, 2026-11-30; the zone is where the android's choice is offered, the
// locator is the tube's eye, 1.5 m up, and a walk toward it went round to the neighbour's zone).
bool ZoneNamedAfter(const std::string& zn, const std::string& key) {
    if (zn.size() < 2 || zn[0] != 'z') return false;
    if (zn.compare(1, key.size(), key) == 0) return true;
    size_t digits = key.find_last_not_of("0123456789") + 1;
    if (digits < 4 || digits == key.size()) return false;
    std::string stem = key.substr(0, digits), num = key.substr(digits);
    if (zn.size() <= 1 + stem.size() + num.size() || zn.compare(1, stem.size(), stem) != 0 ||
        zn.compare(zn.size() - num.size(), num.size(), num) != 0)
        return false;
    for (size_t i = 1 + stem.size(); i < zn.size() - num.size(); ++i)
        if (!isalpha(static_cast<unsigned char>(zn[i]))) return false;
    return true;
}

// Storeys are about 2.6 m apart; interaction points sit up to ~1.3 m above the floor.
int FloorOf(float dy) { return dy > 2.2f ? 1 : dy < -2.2f ? -1 : 0; }
std::vector<Item> g_all;    // last scan, every category
// Name parts (lower case) of the current objective's hint (hints.txt): places matching one are listed at any distance
// and on any floor (05M: the next graffiti of the trail is 45 m away, a storey down; the usual 40 m cut hid it).
std::vector<std::string> g_wanted;
bool Wanted(const std::string& prettyName) {
    if (g_wanted.empty()) return false;
    std::string l = prettyName;
    for (auto& c : l) c = char(std::tolower((unsigned char)c));
    for (auto& w : g_wanted)
        if (l.find(w) != std::string::npos) return true;
    return false;
}
constexpr float kWantedRange = 200.0f;
std::vector<Item> g_items;  // the current category
int g_cat = 0;        // item category of the views 1..3
int g_view = 0;       // 0 actions (visible prompts / current choices), 1 places, 2 people, 3 objects
constexpr int kViews = 4;

void FilterCategory() {
    g_items.clear();
    for (auto& it : g_all)
        if (it.cat == g_cat) g_items.push_back(it);
}
std::set<std::string> g_reachedGps;  // GPS destinations the player already stood at (objective done)
int g_sel = 0;
DWORD g_chosenAt = 0;  // when the player last chose an item in the places / people / objects views
DWORD g_chosenUsed = 0;  // the g_chosenAt that B or Enter already acted on (a choice is used once)

std::string Describe(const world::Pose& me, const Item& it) {
    float dx = it.pos.x - me.pos.x, dz = it.pos.z - me.pos.z;
    int d = int(std::lround(std::sqrt(dx * dx + dz * dz)));
    std::string out = it.name + ", " + text::Plural("distance_m", d) + ", " + Direction(me, it.pos);
    if (it.floor) out += ", " + text::Mod(it.floor > 0 ? "floor_up" : "floor_down");
    // In another named area than the player's (06CB "Red room"): what a sighted player sees of where it stands.
    std::string area = areas::NameAt(it.pos);
    if (!area.empty() && area != areas::NameAt(me.pos)) out += ", " + area;
    return out;
}

bool Scan(world::Pose& me, bool quiet = false);

std::string CategoryName() {
    static const char* k[] = {"cat_places", "cat_people", "cat_objects"};
    return text::Mod(k[g_cat]);
}

}  // namespace

void Init() {}

void NextCategory(int delta) {
    g_view = ((g_view + delta) % kViews + kViews) % kViews;
    if (g_view == 0) {
        if (!choices::SpeakCurrent()) prompts::SelectStep(0);
        return;
    }
    world::Pose me;
    if (!Scan(me)) return;
    g_cat = g_view - 1;
    FilterCategory();
    g_sel = 0;
    g_chosenAt = GetTickCount();
    std::string out = CategoryName() + ", " + std::to_string(g_items.size());
    if (!g_items.empty()) out += ". " + Describe(me, g_items[0]);
    speech::Say(out);
}

void Select(int delta) {
    if (g_view == 0) {
        prompts::SelectStep(delta);
        return;
    }
    world::Pose me;
    if (g_items.empty() && !Scan(me)) return;
    if (g_items.empty()) {
        speech::Say(text::Mod("scan_empty"));
        return;
    }
    if (!world::PlayerPose(me)) return;
    int n = int(g_items.size());
    g_sel = ((g_sel + delta) % n + n) % n;
    g_chosenAt = GetTickCount();
    speech::Say(Describe(me, g_items[g_sel]) + ". " + text::NofM(g_sel + 1, n));
}

unsigned long ChosenTick() { return g_chosenAt; }

bool ChosenSince(unsigned long tick) {
    return g_view != 0 && !g_items.empty() && g_chosenAt && g_chosenAt != g_chosenUsed &&
           (!tick || int(g_chosenAt - tick) > 0);
}

void FocusSelected() {
    if (g_view == 0 || g_items.empty()) return;
    const Item& it = g_items[std::min<size_t>(g_sel, g_items.size() - 1)];
    g_chosenUsed = g_chosenAt;
    LOG("scanner: Enter on chosen '%s'", it.name.c_str());
    prompts::SetFocus(it.action, it.pos, it.name, it.cat == 0);
    if (it.hasApproach) prompts::SetApproach(it.approach);
}

// Spots of the level's script zones 1.5-10 m from a person, nearest to them first (at most 12): where to go when the
// person is shut away (02C, 2026-12-02: Hank behind the police cordon; the cordon's zones are on the street side).
static std::vector<world::Vec3> NearPersonSpots(const world::Vec3& pos) {
    std::vector<world::Vec3> out;
    for (auto& z : world::Zones())
        for (auto& sp : z.shapes) {
            float d = std::hypot(sp.x - pos.x, sp.z - pos.z);
            if (d >= 1.5f && d <= 10.0f && std::fabs(sp.y - pos.y) < 2.2f) out.push_back(sp);
        }
    std::sort(out.begin(), out.end(), [&](const world::Vec3& a, const world::Vec3& b) {
        return std::hypot(a.x - pos.x, a.z - pos.z) < std::hypot(b.x - pos.x, b.z - pos.z);
    });
    if (out.size() > 12) out.resize(12);
    return out;
}

void WalkToSelected() {
    if (g_view == 0) {  // actions are performed with Enter, where they are
        speech::Say(text::Mod("walk_actions"));
        return;
    }
    world::Pose me;
    if (g_items.empty() && !Scan(me)) return;
    if (g_items.empty()) {
        speech::Say(text::Mod("scan_empty"));
        return;
    }
    const Item& it = g_items[std::min<size_t>(g_sel, g_items.size() - 1)];
    g_chosenUsed = g_chosenAt;
    LOG("scanner: walk to '%s' (%.2f, %.2f, %.2f) action %s", it.name.c_str(), it.pos.x, it.pos.y, it.pos.z,
        it.action.c_str());
    prompts::SetFocus(it.action, it.pos, it.name, it.cat == 0);  // Enter then performs (or searches for) its action
    if (it.hasApproach) prompts::SetApproach(it.approach);
    // People: stop next to them (scenes start when the player reaches the character, e.g. Todd at his door);
    // places and objects: 2.5 m, where their prompt is drawn.
    float arrive = it.cat == 1 ? 1.3f : 2.5f;
    if (prompts::LeaveView()) {  // a magazine / close-up is open: leave it, then walk
        world::Vec3 pos = it.pos;
        std::string name = it.name;
        bool person = it.cat == 1;
        std::thread([pos, name, arrive, person] {
            Sleep(2000);
            autowalk::WalkTo(pos, name, arrive, person);
        }).detach();
        return;
    }
    // (The walk goes to the place itself even when it has an approach spot: Qr Code 02's prompt shows near the
    // graffiti, not at its zone. The walk stops where the place's prompt is drawn: prompts::Tick.)
    autowalk::WalkTo(it.pos, it.name, arrive, it.cat == 1);
    g_follow = {};
    if (it.cat == 1 && it.object) g_follow = {it.object, it.name, it.pos, GetTickCount(), 0};
    // No path to the place itself (05M Qr Code 04, behind a fence): its script zones' spots next; the one on the
    // street side is where EXAMINAR is offered.
    if (!it.approaches.empty()) autowalk::AddApproaches(it.approaches);
    else if (it.cat == 1) autowalk::AddApproaches(NearPersonSpots(it.pos), true);
}

void FaceSelected() {
    LOG("scanner: face selected (view %d, %zu items)", g_view, g_items.size());
    if (g_view == 0 || g_items.empty()) return;
    facing::Face(g_items[std::min<size_t>(g_sel, g_items.size() - 1)].pos);
}

static std::string Lower(std::string s) {
    for (auto& c : s) c = char(tolower((unsigned char)c));
    return s;
}

bool SelectMatching(const std::string& part) {
    world::Pose me;
    if (!Scan(me)) return false;
    std::string want = Lower(part);
    for (int pass = 0; pass < 2; ++pass)  // an exact name first ("Alice" the person, not "Alice Shelves")
    for (int cat = 0; cat < 3; ++cat) {
        g_cat = cat;
        FilterCategory();
        for (size_t i = 0; i < g_items.size(); ++i)
            if (pass == 0 ? Lower(g_items[i].name) == want : Lower(g_items[i].name).find(want) != std::string::npos) {
                g_view = cat + 1;
                g_sel = int(i);
                g_chosenAt = GetTickCount();  // chosen as with Tab: Enter / B act on it
                speech::Say(CategoryName() + ". " + Describe(me, g_items[i]) + ". " +
                            text::NofM(int(i) + 1, int(g_items.size())));
                return true;
            }
    }
    LOG("scanner: nothing matches '%s'", part.c_str());
    speech::Say(text::Mod("scan_empty"));
    return false;
}

namespace {
std::mutex g_objMu;
std::vector<std::string> g_objQueue;  // g_objMu
DWORD g_objAt = 0;                    // g_objMu: last queued
DWORD g_objNewAt = 0;                 // g_objMu: when the game last gave a new objective (not a retry or O)
// g_objMu: the latest objective that named a place (a hint, or a thing named after it chosen by SuggestFor): O
// points at it again (2026-12-01: O re-read "ADMINISTRALE A CARL SU MEDICINA" but only hinted objectives were
// pointed at again).
std::string g_lastGoal;
DWORD g_lastGoalAt = 0;  // g_objMu

// Words of a developer name that may name the objective's subject ("Bus", "Alice", "Light"): 3+ letters, not filler.
std::vector<std::string> NameWords(const std::string& name) {
    // Filler and the verbs objective ids start with ("Plates Take" must not match TAKEBUS).
    static const std::set<std::string> kSkip = {
        "the", "and", "for", "with", "from", "room", "floor", "big", "small", "take", "get", "put", "find", "use",
        "open", "close", "turn", "reach", "follow", "hide", "save", "check", "protect", "serve", "look", "talk",
        "leave", "stop", "help", "wait", "run", "call", "read", "pick", "give", "push", "pull", "fix", "clean",
        "enter", "exit", "lock", "search", "make", "bring", "play", "go", "back", "join", "escape", "avoid", "keep",
        // directions and pace (02C, 2026-12-01: the reconstruction result FELLDOWN picked the zone "Connor Slow Down")
        "down", "slow", "fast", "out", "over", "under"};
    std::vector<std::string> out;
    std::string w;
    for (size_t i = 0; i <= name.size(); ++i) {
        char c = i < name.size() ? name[i] : ' ';
        if (std::isalpha((unsigned char)c)) {
            w += char(std::tolower((unsigned char)c));
        } else {
            if (w.size() >= 3 && !kSkip.count(w)) out.push_back(w);
            w.clear();
        }
    }
    return out;
}

// The part of an objective key that names it: THOUGHTS_0201K_TAKEBUS -> "takebus".
std::string ObjectiveStem(const std::string& key) {
    size_t a = key.find('_'), b = a == std::string::npos ? a : key.find('_', a + 1);
    std::string s = b == std::string::npos ? key : key.substr(b + 1);
    std::string out;
    for (char c : s)
        if (std::isalpha((unsigned char)c)) out += char(std::tolower((unsigned char)c));
    return out;
}

// Objective ids carry their chapter: THOUGHTS_0201M_… belongs to 02M ("02" + its last letter). The same text in
// another chapter's id (THOUGHTS_0301M_CARL shown during 02M's ending) is not this chapter's goal.
bool KeyInChapter(const std::string& key, const std::string& chapter) {
    size_t a = key.find('_'), b = a == std::string::npos ? a : key.find('_', a + 1);
    if (b == std::string::npos || chapter.size() < 3) return false;
    std::string seg = key.substr(a + 1, b - a - 1);
    // The chapter code's character letter follows its two digits; a variant letter may come after it ("06CA",
    // "01KB": comparing the last letter dropped every 06CA objective, "BUSCA A AMANDA", 2026-11-29).
    return seg.size() >= 3 && seg.compare(0, 2, chapter, 0, 2) == 0 && seg.back() == chapter[2];
}

// Objectives whose id does not name the thing to go to (THOUGHTS_0401K_BREAKFAST -> the "Go Find Food" spot):
// dbh_access\scenes\hints.txt, lines "KEY=name part" (case-insensitive part of a scanner name). Data, not code:
// one line per such objective as the playthrough finds them.
const std::map<std::string, std::string>& Hints() {
    static std::map<std::string, std::string> h;
    static bool loaded = false;
    if (loaded) return h;
    loaded = true;
    FILE* f = _wfopen((log::Dir() + L"scenes\\hints.txt").c_str(), L"rb");
    if (!f) return h;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        std::string l = line;
        while (!l.empty() && (unsigned char)l.back() <= ' ') l.pop_back();
        size_t eq = l.find('=');
        if (l.empty() || l[0] == '#' || eq == std::string::npos) continue;
        h[l.substr(0, eq)] = Lower(l.substr(eq + 1));
    }
    fclose(f);
    LOG("scanner: %zu objective hints", h.size());
    return h;
}

// Returns true when an objective has a hint but nothing matching it was found (the game may register the place a
// moment after it shows the objective: 05M "BUSCA ESTE GRAFITI", 2026-11-28): the caller retries.
// Thoughts that are not goals: hint value "-", KEY or KEY_PREFIX* (05K: THOUGHTS_0501K_MYNAMEISKARA01..10, Kara's
// name coming back letter by letter, chose "Coat Kara").
bool NoTarget(const std::string& k) {
    for (auto& [name, v] : Hints()) {
        if (v != "-") continue;
        if (name == k) return true;
        if (!name.empty() && name.back() == '*' && k.compare(0, name.size() - 1, name, 0, name.size() - 1) == 0)
            return true;
    }
    return false;
}

bool SuggestFor(std::vector<std::string> keys) {
    std::string chapter = scenes::Chapter();
    std::erase_if(keys, [&](const std::string& k) { return !KeyInChapter(k, chapter) || NoTarget(k); });
    if (keys.empty()) return false;
    // A thought without a hint (tutorial lines, "PISTA ACTUALIZADA") keeps the hinted objective's places listed far
    // away (05M, 2026-11-28: after Qr Code 02 the next graffiti, 48 m off, dropped out of the list).
    std::vector<std::string> wanted;
    for (auto& k : keys) {
        auto h = Hints().find(k);
        if (h != Hints().end()) wanted.push_back(h->second);
    }
    if (!wanted.empty()) g_wanted = wanted;
    world::Pose me;
    if (!Scan(me, true)) return false;  // no player (a flowchart, a loading screen): an automatic helper stays silent
    for (auto& k : keys) {
        auto h = Hints().find(k);
        if (h == Hints().end()) continue;
        const Item* hit = nullptr;
        for (auto& it : g_all)
            if (Lower(it.name).find(h->second) != std::string::npos && (!hit || it.dist < hit->dist)) hit = &it;
        if (!hit) continue;
        Item chosen = *hit;
        g_cat = chosen.cat;
        FilterCategory();
        for (size_t i = 0; i < g_items.size(); ++i)
            if (g_items[i].name == chosen.name && g_items[i].pos.x == chosen.pos.x && g_items[i].pos.z == chosen.pos.z)
                g_sel = int(i);
        g_view = g_cat + 1;
        g_chosenAt = GetTickCount();
        LOG("scanner: objective %s -> '%s' (hint '%s')", k.c_str(), chosen.name.c_str(), h->second.c_str());
        {
            std::lock_guard lk(g_objMu);
            g_lastGoal = k;
            g_lastGoalAt = GetTickCount();
        }
        speech::Say(text::Format("objective_target", Describe(me, chosen)));
        return false;
    }
    if (!wanted.empty()) {
        LOG("scanner: objective %s: hint '%s' matches nothing yet", keys[0].c_str(), g_wanted[0].c_str());
        return true;
    }
    // Objective ids end with what they are about (TAKEBUS, GOTOALICE, TURNTHELIGHT): a name word at the end of the
    // stem beats one inside it ("take" in "Plates Take"); then a name that is just that word, people, a longer
    // word, and the nearest.
    const Item* best = nullptr;
    int bestScore = -1;
    float bestD = 1e9f;
    std::string why;
    for (auto& k : keys) {
        std::string stem = ObjectiveStem(k);
        bool roomGoal = false;
        for (const char* tail : {"room", "area", "floor"}) {
            size_t n = strlen(tail);
            if (stem.size() > n + 3 && stem.compare(stem.size() - n, n, tail) == 0) {
                stem.resize(stem.size() - n);
                roomGoal = true;
            }
        }
        if (stem.size() < 3) continue;
        for (auto& it : g_all) {
            if (it.dist < 1.5f || it.dist > 40.0f) continue;
            auto words = NameWords(it.name);
            for (auto& w : words) {
                size_t at = stem.rfind(w);
                if (at == std::string::npos) continue;
                // The end of the id is usually the object (TAKEBUS); inside it, only a thing named by that one word
                // (MAKELEOLEAVE -> "Leo"; CARLSAID must not lead to "Coat Carl Removed").
                bool atEnd = at + w.size() == stem.size();
                if (!atEnd && words.size() != 1) continue;
                // A word many things share names the place, not a target ("Lavo ..." in the laundromat: the goal
                // THOUGHTS_0301K_LAVO is "change clothes").
                // ...unless the goal is that word itself and the thing is a place (RECEPTION -> place "Android
                // Reception 01" among "Android Cop Reception (2)"...: 03C police station).
                if (words.size() != 1 && !(w == stem && it.cat == 0)) {
                    int sharing = 0;
                    for (auto& o : g_all) {
                        std::string ln = o.name;
                        for (auto& c : ln) c = char(std::tolower((unsigned char)c));
                        sharing += ln.find(w) != std::string::npos;  // "Lavomatic ..." shares "lavo"
                    }
                    if (sharing >= 3) continue;
                }
                int score = (atEnd ? 1000 : 0) + (words.size() == 1 ? 200 : 0) +
                            (it.cat == 1 ? 100 : 0) +
                            (roomGoal && it.cat == 0 ? 300 : 0) + int(w.size()) * 10;
                if (score > bestScore || (score == bestScore && it.dist < bestD)) {
                    best = &it;
                    bestScore = score;
                    bestD = it.dist;
                    why = k;
                }
            }
        }
    }
    if (!best) {
        LOG("scanner: objective %s: nothing nearby named after it", keys.empty() ? "" : keys[0].c_str());
        // A later objective naming nothing: the old goal is done (02C, 2026-12-01: O pointed at Hank all through
        // the crime scene), unless it came with it (a sub-step: 01MB "VE AL PISO DE ARRIBA" right after "OCUPATE DE
        // CARL"). Results ("...VALIDATED") change nothing.
        bool result = !keys.empty() && keys[0].size() > 9 && keys[0].compare(keys[0].size() - 9, 9, "VALIDATED") == 0;
        std::lock_guard lk(g_objMu);
        if (!result && !keys.empty() && keys[0] != g_lastGoal && GetTickCount() - g_lastGoalAt > 5000) g_lastGoal.clear();
        return false;
    }
    Item chosen = *best;
    g_cat = chosen.cat;
    FilterCategory();
    for (size_t i = 0; i < g_items.size(); ++i)
        if (g_items[i].name == chosen.name && g_items[i].pos.x == chosen.pos.x && g_items[i].pos.z == chosen.pos.z)
            g_sel = int(i);
    g_view = g_cat + 1;
    g_chosenAt = GetTickCount();
    LOG("scanner: objective %s -> '%s' (%.1f m), selected", why.c_str(), chosen.name.c_str(), chosen.dist);
    {
        std::lock_guard lk(g_objMu);
        g_lastGoal = why;
        g_lastGoalAt = GetTickCount();
    }
    speech::Say(text::Format("objective_target", Describe(me, chosen)));
    return false;
}
}  // namespace

bool HasHint(const std::string& key) { return Hints().count(key) > 0; }

void QueueObjective(const std::string& key) {
    std::lock_guard lk(g_objMu);
    g_objQueue.push_back(key);
    g_objAt = GetTickCount();
    if (key.size() < 9 || key.compare(key.size() - 9, 9, "VALIDATED") != 0) g_objNewAt = g_objAt;
    auto h = Hints().find(key);
    // A new objective naming nothing nearby keeps the last goal: it is often a step of it (01MB: "VE AL PISO DE ARRIBA
    // A DESPERTAR A CARL" under "OCUPATE DE CARL" -> Carl).
    if (h != Hints().end() && h->second != "-") g_lastGoal = key;
}

void RepeatObjective() {
    std::lock_guard lk(g_objMu);
    if (g_lastGoal.empty()) return;
    LOG("scanner: objective %s again (O)", g_lastGoal.c_str());
    g_objQueue.push_back(g_lastGoal);
    g_objAt = GetTickCount();
}

void StopFollow() {
    if (g_follow.object) LOG("follow: stopped by the player");
    g_follow = {};
}

namespace {
void FollowTick() {
    if (!g_follow.object) return;
    DWORD now = GetTickCount();
    if (autowalk::Active() || prompts::Searching()) {
        g_follow.walkEnded = 0;
        return;
    }
    if (!g_follow.walkEnded) g_follow.walkEnded = now;
    // A conversation is playing: the scene places the characters (05K: following Zlatko through his welcome speech
    // fought the scene and spoke "Detenido a 3 metros" over it). Wait until it has been quiet for 6 s.
    if (now - subtitles::LastLineAt() < 6000) {
        g_follow.lastMove = now;  // the 30 s patience counts from the end of the talk
        return;
    }
    // Something to do here: the player takes over.
    if (!prompts::VisibleActions().empty() || choices::AnyShown()) {
        LOG("follow: '%s' ends (a prompt or choice is shown)", g_follow.name.c_str());
        g_follow = {};
        return;
    }
    world::Pose them, me;
    if (!world::EntityPose(g_follow.object, them) || !world::PlayerPose(me)) {
        g_follow = {};
        return;
    }
    float moved = std::hypot(them.pos.x - g_follow.last.x, them.pos.z - g_follow.last.z);
    float d = std::hypot(them.pos.x - me.pos.x, them.pos.z - me.pos.z);
    if (moved > 1.5f) g_follow.lastMove = now;
    if (now - g_follow.lastMove > 30000) {
        LOG("follow: '%s' stayed put for 30 s", g_follow.name.c_str());
        g_follow = {};
        return;
    }
    if (d > 3.0f && moved > 1.5f && now - g_follow.walkEnded > 800) {
        LOG("follow: '%s' moved %.1f m, %.1f m away: walking after them", g_follow.name.c_str(), moved, d);
        Follow keep = g_follow;
        keep.last = them.pos;
        keep.walkEnded = 0;
        autowalk::WalkTo(them.pos, keep.name, 1.3f, true);
        autowalk::QuietNext();
        autowalk::AddApproaches(NearPersonSpots(them.pos), true);  // the first walk was announced; the re-walks talk over no scene
        g_follow = keep;
    }
}
}  // namespace

void Tick() {
    FollowTick();
    std::vector<std::string> keys;
    {
        std::lock_guard lk(g_objMu);
        // The same text can be several keys (chapters share objectives): take them together, after the objective
        // itself was spoken.
        if (g_objQueue.empty() || int(GetTickCount() - g_objAt) < 400) return;  // signed: retries set it ahead
        keys.swap(g_objQueue);
    }
    {
        DWORD newAt;
        {
            std::lock_guard lk(g_objMu);
            newAt = g_objNewAt;
        }
        if (newAt) prompts::EndPlaceSearch(newAt);
    }
    // Inside a reconstruction or a clue close-up the game's thoughts are results ("EL DIVERGENTE COGIO UN CUCHILLO",
    // 02C 2026-12-01): pointing at "knife" there turned the player's next Enter into a walk out of the view.
    if (reconstruct::Active() || analysis::Active()) {
        LOG("scanner: objective %s during a reconstruction / analysis view: not a goal", keys[0].c_str());
        return;
    }
    // The player is already going somewhere: keep the objective for when the walk / search ends (06MA, 2026-11-28:
    // "PROPONLE UN PLAN A SIMON" arrived while the crate's search was finishing and was dropped).
    if (autowalk::Active() || facing::Steering() || prompts::Searching()) {
        std::lock_guard lk(g_objMu);
        if (g_objQueue.empty()) {
            g_objQueue = keys;
            g_objAt = GetTickCount() + 600;
        }
        return;
    }
    static int retries = 0;
    if (SuggestFor(keys)) {
        if (++retries <= 8) {  // again in 2 s, up to 16 s (05M: the next graffiti registers ~5 s after the clue)
            std::lock_guard lk(g_objMu);
            if (g_objQueue.empty()) {
                g_objQueue = keys;
                g_objAt = GetTickCount() + 1600;
            }
        } else {
            retries = 0;
        }
    } else {
        retries = 0;  // found (or no hint): the next objective starts its own count
    }
}

bool InActionsView() { return g_view == 0; }
std::string SelectedName() {
    if (g_view == 0 || g_items.empty()) return "";
    return g_items[std::min<size_t>(g_sel, g_items.size() - 1)].name;
}

void DumpAll() {
    world::Pose me;
    if (!Scan(me)) return;
    for (auto& it : g_all)
        LOG("scanner item: cat %d '%s' %.1f m floor %d action '%s' at (%.2f, %.2f, %.2f)", it.cat, it.name.c_str(),
            it.dist, it.floor, it.action.c_str(), it.pos.x, it.pos.y, it.pos.z);
}

namespace {
// The CHARACTER class also holds props and animals: collectible magazines ("Magazine The Nest"), cars ("Hank Car"),
// doors ("Wardrobe Door"), spare body parts in Jericho ("Arms R (2)", "Leg L 02"), pigeons, placeholders ("Empty
// Character Hamburger") - observed 05C / 06MA / 05K, 2026-11-28. Those are objects, not people. (No structural
// flag found yet. Refuted 2026-12-01, 01MB: the locomotion component (kRvaGetLoco, create = 0) is null for every
// CHARACTER instance, Markus and Carl included, until one walks.)
bool PropName(const std::string& pretty) {
    static const char* kWords[] = {"magazine", "car", "door", "arms", "arm", "leg", "legs", "head", "torso",
                                   "pigeon", "pigeons", "bird", "fish", "feathers", "debris",
                                   // 05K Zlatko's house: "Coat Kara", "Couch A", "Curtain Basement", "Cable 01Basement",
                                   // "Swing Garden", "Alice Book Living", "Workshop Bust"
                                   "coat", "couch", "curtain", "cable", "swing", "book", "bust",
                                   // 06C Hank's house: "Hank Shirt (3)", "Hank Shirt Ball (3)", "Umbrella 01"
                                   "shirt", "umbrella", "ball",
                                   // 06MB docks: "Bag Simon", "Bag Josh", "Crane Dock Normal 01"
                                   "bag", "crane",
                                   // 06CB Eden Club: "Victim Wallet", "Customer Traci Out Path (4)" (route markers)
                                   "wallet", "path",
                                   // 01MB Carl's house: "Pillow", "Stair Lift", "Painting Sheet Left", "Package Vasari",
                                   // "Wheelchair Painter", "Paint Arm", "Tv Speaker", "Bus Local", "Test Car"
                                   "pillow", "lift", "sheet", "package", "wheelchair", "painting", "paint", "speaker",
                                   "tv", "bus"};
    std::string lower = pretty;
    for (auto& ch : lower) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    if (lower.rfind("empty character", 0) == 0) return true;
    std::string word;
    for (char c : lower + " ") {
        if (isalpha(static_cast<unsigned char>(c))) {
            word += c;
            continue;
        }
        // Plurals too ("Bedroom Curtains", "Pigeons").
        std::string single = word.size() > 3 && word.back() == 's' ? word.substr(0, word.size() - 1) : word;
        for (const char* w : kWords)
            if (word == w || single == w) return true;
        word.clear();
    }
    return false;
}

bool Scan(world::Pose& me, bool quiet) {
    uintptr_t self = 0;
    if (!world::PlayerPose(me, &self)) {
        if (!quiet) speech::Say(text::Mod("no_player"));
        return false;
    }
    std::vector<Item> items;
    // Points of interest first: the game's own interactable spots ("slTerraceDoor", "slExamineDeadCop"). The action
    // offered there is an unnamed engine action with a label next to it (same rule as the prompts' target names).
    auto acts = world::Interactions();
    auto actionAt = [&acts](const world::Vec3& p) {
        std::string label;
        float best = 0.6f;  // on the spot itself: a neighbour's action 1 m away is not this place's
        for (auto& a : acts) {
            if (a.label.empty()) continue;  // labelled = usable now (its prompt shows when in range)
            float d = std::hypot(a.pos.x - p.x, a.pos.z - p.z);
            if (d < best && std::fabs(a.pos.y - p.y) < 1.5f) {
                best = d;
                label = a.label;
            }
        }
        return label;
    };
    const auto zones = world::Zones();
    for (auto& it : acts) {
        if (it.name.size() < 3 || it.name.compare(0, 2, "sl") != 0 || Hidden(it.name)) continue;
        std::string n = it.name.substr(2);
        if (n.rfind("A3D", 0) == 0) n = n.substr(3);
        float dx = it.pos.x - me.pos.x, dy = it.pos.y - me.pos.y, dz = it.pos.z - me.pos.z;
        float d = std::sqrt(dx * dx + dz * dz);
        if (d > (Wanted(Pretty(n)) ? kWantedRange : 40)) continue;
        Item item{Pretty(n), d, it.pos, 0};
        // "Hokami" spots are things to look at (the game's "hold Q to look" hints), not places to use.
        // Also "OKAMI..." spots (06MA Jericho: "slOKAMIra9Ground", rA9 written on the floor).
        if (item.name.rfind("Hokami ", 0) == 0) item.name = text::Format("look_spot", item.name.substr(7));
        else if (n.rfind("OKAMI", 0) == 0 && n.size() > 5) item.name = text::Format("look_spot", Pretty(n.substr(5)));
        // 05K Zlatko's house: "slWatchOstrich", "slWatchPoolTable" are look spots too.
        else if (n.rfind("Watch", 0) == 0 && n.size() > 5 && isupper(static_cast<unsigned char>(n[5])))
            item.name = text::Format("look_spot", Pretty(n.substr(5)));
        item.floor = FloorOf(dy);
        item.action = actionAt(it.pos);
        if (!item.action.empty()) item.name = prompts::LabelFor(item.action) + ": " + item.name;
        // The script zone named after the locator is where its prompt is offered (05M, 2026-11-28: "slQrCode03" is
        // high on a wall; "zQRCode03Rainbow"'s shapes are on the street in front; walking under the locator never
        // showed EXAMINAR). Its shape nearest the locator, within 8 m.
        {
            std::string key = Alnum(it.name.substr(2));
            if (key.size() >= 4)
                for (auto& z : zones) {
                    if (!ZoneNamedAfter(Alnum(z.name), key)) continue;
                    for (auto& sp : z.shapes) {
                        float sd = std::hypot(sp.x - it.pos.x, sp.z - it.pos.z);
                        if (sd < 8.0f) item.approaches.push_back(sp);
                        float cur = item.hasApproach ? std::hypot(item.approach.x - it.pos.x, item.approach.z - it.pos.z)
                                                     : 8.0f;
                        if (sd < cur) item.approach = sp, item.hasApproach = true;
                    }
                }
        }
        std::sort(item.approaches.begin(), item.approaches.end(), [&](const world::Vec3& a, const world::Vec3& b) {
            return std::hypot(a.x - it.pos.x, a.z - it.pos.z) < std::hypot(b.x - it.pos.x, b.z - it.pos.z);
        });
        items.push_back(item);
    }
    // Trigger zones of the level's scripts ("zStudioPlaceCarl": the studio scene starts when Carl's wheelchair is pushed
    // into it). Zones that only duplicate a place above, block paths, steer the camera or play sounds are left out.
    {
        // (Script locators "sl..." were tried as places too: in Connor's bar they are mostly markers - blood trail
        // points, NPC spots, camera targets - so they are not listed.)
        static const char* kNoise[] = {"sound", "block", "ignore", "camera", "breakout", "old", "okami", "hokami",
                                       "door", "after", "waiting", "watch", "lock", "coll", "stairs", "entrance",
                                       "react", "dialog", "trigger", "sector", "catt", "npc",
                                       // script switches (03K street): "zActivateMarketandCarPart", "zTrafficLauncher03",
                                       // "zUTurnBusStop", "zRestartAliceFollowAtExit", "zIncommingGarbageTruck"
                                       "activate", "launcher", "uturn", "restart", "incomming", "incoming",
                                       "callback",
                                       // 05K Zlatko's house: "zGameOverHall", "zMeetDoubtChoice", "zMeetEnableBasementWall",
                                       // "zMeetCapAngleOFF" (script switches of the chapter's state machine)
                                       "gameover", "meet", "enable", "disable", "angle"};
        for (auto& z : zones) {
            if (z.name.size() < 3 || z.name[0] != 'z' || Hidden(z.name)) continue;
            std::string lower = z.name;
            for (auto& ch : lower) ch = char(std::tolower(static_cast<unsigned char>(ch)));
            // "zSC…" are script controls (04K motel: "zSCForceCaughtMotel", "zSCHideGaugeCoffee",
            // "zSCMotel01SpeedMultiplierAt", "zSCTpGps"): never a place.
            bool noise = lower.rfind("zsc", 0) == 0 && z.name.size() > 3 && isupper((unsigned char)z.name[3]);
            for (const char* k : kNoise)
                if (lower.find(k) != std::string::npos) noise = true;
            // A zone that starts a talk with someone is where to go to meet them, listed under their name (06C Zen
            // Garden, 2026-11-29: "zGLaunchDialogueAmanda"; Amanda is no entity until the talk starts, and the
            // objective "BUSCA A AMANDA" had nothing to walk to).
            std::string label = Pretty(z.name.substr(1));
            size_t ld = lower.find("launchdialogue");
            if (ld != std::string::npos && ld + 14 < z.name.size()) {
                noise = false;
                label = Pretty(z.name.substr(ld + 14));
            }
            if (noise) continue;
            bool dup = false;
            for (auto& it : items)
                if (it.cat == 0 && std::hypot(it.pos.x - z.center.x, it.pos.z - z.center.z) < 1.5f &&
                    std::fabs(it.pos.y - z.center.y) < 2.0f)
                    dup = true;
            if (dup) continue;
            float dx = z.center.x - me.pos.x, dy = z.center.y - me.pos.y, dz = z.center.z - me.pos.z;
            float d = std::sqrt(dx * dx + dz * dz);
            bool wanted = Wanted(label);
            if (d > (wanted ? kWantedRange : 40) || (!wanted && std::fabs(dy) > 6)) continue;
            Item item{label, d, z.center, 0};
            item.floor = FloorOf(dy);
            item.zone = true;
            items.push_back(item);
        }
    }
    // Usable actions with no point of interest of their own (chores on props: "TIDY" at a pile of clothes): a place
    // named by the action and the nearest object.
    {
        auto objs = world::Instances(world::kScriptObject);
        for (auto& a : acts) {
            if (a.label.empty() || (a.name.size() > 2 && a.name.compare(0, 2, "sl") == 0)) continue;
            bool covered = false;
            for (auto& it : items)
                if (!it.action.empty() && std::hypot(it.pos.x - a.pos.x, it.pos.z - a.pos.z) < 1.5f) covered = true;
            if (covered) continue;
            float dx = a.pos.x - me.pos.x, dy = a.pos.y - me.pos.y, dz = a.pos.z - me.pos.z;
            float d = std::sqrt(dx * dx + dz * dz);
            if (d > 40) continue;
            std::string nearName;
            float best = 2.0f;
            for (auto& o : objs) {
                float od = std::hypot(o.pos.x - a.pos.x, o.pos.z - a.pos.z);
                if (od < best && std::fabs(o.pos.y - a.pos.y) < 2 && !Noise(o.name)) best = od, nearName = Pretty(o.name);
            }
            Item item{prompts::LabelFor(a.label) + (nearName.empty() ? "" : ": " + nearName), d, a.pos, 0};
            item.action = a.label;
            item.floor = FloorOf(dy);
            items.push_back(item);
        }
    }
    // GPS destinations of the current objective ("slGPSVasari"), at any distance; listed first.
    std::vector<Item> gps;
    for (auto& e : world::Instances(world::kScriptLocator)) {
        if (e.name.rfind("slGPS", 0) != 0 || e.name.size() <= 5) continue;
        if (e.pos.x == 0 && e.pos.y == 0 && e.pos.z == 0) continue;
        float dx = e.pos.x - me.pos.x, dz = e.pos.z - me.pos.z;
        float d = std::sqrt(dx * dx + dz * dz);
        if (d < 5) g_reachedGps.insert(e.name);
        if (g_reachedGps.count(e.name)) continue;
        gps.push_back({text::Format("gps_destination", Pretty(e.name.substr(5))), d, e.pos, 0});
    }
    // People and other characters (the CHARACTER class also holds props such as fish).
    for (uint32_t cid : {world::kCharacter, world::kScriptObject}) {
        for (auto& e : world::Instances(cid)) {
            if (e.object == self || Noise(e.name) || Hidden(e.name)) continue;
            // Parked at the world origin, not placed in the level yet ("Traci M 06" at (0, -5, 0), "Hank Shirt Ball (3)"
            // at (0, -3, 0), 06C, 2026-11-29: the objective helper walked Connor to the origin and searched there).
            if (std::fabs(e.pos.x) < 0.01f && std::fabs(e.pos.z) < 0.01f) continue;
            if (e.pos.x == 0 && e.pos.y == 0 && e.pos.z == 0) continue;  // unplaced entities sit at the origin
            float dx = e.pos.x - me.pos.x, dy = e.pos.y - me.pos.y, dz = e.pos.z - me.pos.z;
            int floor = FloorOf(dy);
            if (std::fabs(dy) > 6) continue;  // beyond the next storey (props stored far below the map)
            float d = std::sqrt(dx * dx + dz * dz);
            if (d > (cid == world::kCharacter ? 40.0f : floor ? 12.0f : 20.0f) || (d < 0.6f && !floor))
                continue;  // < 0.6 m on the same storey: carried (coin, tie)
            Item item{Pretty(e.name), d, e.pos, cid == world::kCharacter && !PropName(Pretty(e.name)) ? 1 : 2};
            item.floor = floor;
            if (item.cat == 1) item.object = e.object;
            items.push_back(item);
        }
    }
        // This storey first; places where something can be done now before the others; nearest first.
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        if ((a.floor != 0) != (b.floor != 0)) return a.floor == 0;
        if (a.action.empty() != b.action.empty()) return !a.action.empty();
        if (a.zone != b.zone) return !a.zone;  // the game's interaction points (clues, doors) before trigger zones
        return a.dist < b.dist;
    });
    // Group instances of the same kind ("Fish Neon 1", "Fish Neon 4" -> "Fish Neon", 2): the nearest stands for
    // the group, with the count.
    auto base = [](std::string n) {
        while (!n.empty() && (isdigit((unsigned char)n.back()) || n.back() == ' ')) n.pop_back();
        return n;
    };
    std::vector<Item> grouped;
    std::vector<int> counts;
    for (auto& it : items) {
        std::string b = base(it.name);
        size_t k = 0;
        // The game's interaction points stay one by one: each is its own choice (06CB, 2026-12-01: four witness
        // androids were one "EWitness (4)" and only the nearest could be chosen).
        if (it.cat == 0 && !it.zone) k = grouped.size() + 1;
        for (; k < grouped.size(); ++k)
            if (grouped[k].cat == it.cat && grouped[k].floor == it.floor && base(grouped[k].name) == b) break;
        if (k >= grouped.size()) {
            grouped.push_back(it);
            counts.push_back(1);
        } else {
            ++counts[k];
        }
    }
    for (size_t k = 0; k < grouped.size(); ++k)
        if (counts[k] > 1) grouped[k].name = base(grouped[k].name) + " (" + std::to_string(counts[k]) + ")";
    items = std::move(grouped);
    std::sort(gps.begin(), gps.end(), [](const Item& a, const Item& b) { return a.dist < b.dist; });
    items.insert(items.begin(), gps.begin(), gps.end());
    LOG("scanner: player (%.2f, %.2f, %.2f) fwd (%.2f, %.2f), %zu items", me.pos.x, me.pos.y, me.pos.z, me.fx,
        me.fz, items.size());
    // Keep the chosen item chosen: a rescan (a new objective, Tab after a while) re-sorts by distance, and an
    // index would now name another thing (03C: the helper chose Hank, a second objective rescanned, B walked to
    // Fowler). Same name, nearest to where it was.
    bool had = !g_items.empty() && g_sel >= 0 && g_sel < int(g_items.size());
    Item prev = had ? g_items[g_sel] : Item{};
    g_all = std::move(items);
    FilterCategory();
    g_sel = 0;
    if (had) {
        float bestD = 1e9f;
        for (size_t i = 0; i < g_items.size(); ++i) {
            if (g_items[i].name != prev.name) continue;
            float d = std::hypot(g_items[i].pos.x - prev.pos.x, g_items[i].pos.z - prev.pos.z);
            if (d < bestD) bestD = d, g_sel = int(i);
        }
    }
    return true;
}
}  // namespace

}  // namespace dbha::scanner
