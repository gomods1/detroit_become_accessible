#include "features/areas.h"

#include <windows.h>

#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

#include "core/log.h"
#include "core/speech.h"
#include "features/scenes.h"
#include "features/screens.h"

namespace dbha::areas {
namespace {

struct Box {
    std::string chapter, id;
    float x1, z1, x2, z2;
    float y1 = -1e9f, y2 = 1e9f;
};

std::mutex g_mu;
std::vector<Box> g_boxes;
bool g_loaded = false;
std::string g_current;     // area id the player is in (announced)
std::string g_candidate;   // area id seen last tick, not yet held long enough
DWORD g_candidateSince = 0;
std::string g_chapter;     // chapter the state above belongs to

constexpr DWORD kHoldMs = 1000;  // stay this long in a new area before it is announced (doorways, corners)
constexpr DWORD kPollMs = 250;
// The current area holds until the player is this far out of it: walking along a border (06CB, 2026-12-01: a walk
// stuck between the red and blue rooms said "Sala roja" / "Sala azul" six times in 20 s).
constexpr float kLeaveMargin = 1.5f;

void Load() {  // g_mu held
    if (g_loaded) return;
    g_loaded = true;
    FILE* f = _wfopen((log::Dir() + L"scenes\\areas.txt").c_str(), L"rb");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        char ch[16] = {}, id[64] = {};
        Box b;
        int n = sscanf_s(line, "%15s %63s %f %f %f %f %f %f", ch, (unsigned)sizeof ch, id, (unsigned)sizeof id, &b.x1, &b.z1,
                         &b.x2, &b.z2, &b.y1, &b.y2);
        if (n != 6 && n != 8) continue;
        if (b.x1 > b.x2) std::swap(b.x1, b.x2);
        if (b.z1 > b.z2) std::swap(b.z1, b.z2);
        b.chapter = ch;
        b.id = id;
        g_boxes.push_back(b);
    }
    fclose(f);
    LOG("areas: %zu boxes", g_boxes.size());
}

std::string IdAt(const std::string& chapter, const world::Vec3& p) {  // g_mu held
    Load();
    for (auto& b : g_boxes)
        if (b.chapter == chapter && p.x >= b.x1 && p.x <= b.x2 && p.z >= b.z1 && p.z <= b.z2 && p.y >= b.y1 && p.y <= b.y2)
            return b.id;
    return {};
}

// Is p inside one of area `id`'s boxes grown by `margin` metres (horizontally)?
bool Near(const std::string& chapter, const std::string& id, const world::Vec3& p, float margin) {  // g_mu held
    for (auto& b : g_boxes)
        if (b.chapter == chapter && b.id == id && p.x >= b.x1 - margin && p.x <= b.x2 + margin &&
            p.z >= b.z1 - margin && p.z <= b.z2 + margin && p.y >= b.y1 && p.y <= b.y2)
            return true;
    return false;
}

std::string Key(const std::string& chapter, const std::string& id) { return "AREA:" + chapter + ":" + id; }

std::string NameOf(const std::string& chapter, const std::string& id) {
    if (id.empty()) return {};
    std::string d = scenes::Text(Key(chapter, id));
    return d.empty() ? std::string() : scenes::Title(d);
}

}  // namespace

std::string NameAt(const world::Vec3& p) {
    std::string ch = scenes::Chapter(), id;
    {
        std::lock_guard lk(g_mu);
        id = IdAt(ch, p);
    }
    return NameOf(ch, id);
}

std::string Current() {
    std::string ch, id;
    {
        std::lock_guard lk(g_mu);
        ch = g_chapter;
        id = g_current;
    }
    return NameOf(ch, id);
}

void Tick() {
    static DWORD lastPoll = 0;
    DWORD now = GetTickCount();
    if (now - lastPoll < kPollMs) return;
    lastPoll = now;
    std::string ch = scenes::Chapter();
    world::Pose me;
    if (ch.empty() || !world::PlayerPose(me)) return;
    std::string id, announce;
    {
        std::lock_guard lk(g_mu);
        if (ch != g_chapter) {  // a new chapter: nothing announced there yet
            g_chapter = ch;
            g_current.clear();
            g_candidate.clear();
        }
        id = IdAt(ch, me.pos);
        if (!g_current.empty() && id != g_current && Near(ch, g_current, me.pos, kLeaveMargin)) id = g_current;
        // Only while the player walks the character: cinematics move it too, and a menu freezes the game.
        bool free = !screens::MenuOpen() && world::CinematicCameraLayers() == 0 && world::GameplayCameraInput() == 1;
        if (id == g_current || !free) {
            g_candidate.clear();
            return;
        }
        if (id != g_candidate) {
            g_candidate = id;
            g_candidateSince = now;
            return;
        }
        if (now - g_candidateSince < kHoldMs) return;
        LOG("areas: player %s -> %s at (%.2f, %.2f, %.2f)", g_current.c_str(), id.c_str(), me.pos.x, me.pos.y, me.pos.z);
        g_current = id;
        g_candidate.clear();
        announce = id;
    }
    if (announce.empty()) return;  // left every area: nothing to say
    // The first visit since the load: the whole description (its first sentence is the name); later: the name.
    if (!scenes::Describe(Key(ch, announce))) {
        std::string name = NameOf(ch, announce);
        if (!name.empty()) speech::Say(name);
    }
}

}  // namespace dbha::areas
