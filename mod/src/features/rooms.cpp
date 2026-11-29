#include "features/rooms.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <set>

#include "core/log.h"

namespace dbha::rooms {
namespace {

struct Shape {
    std::string room;
    world::Vec3 pos;
};

bool RoomZone(const world::Zone& z) {
    if (z.shapes.size() < 4 || z.name.empty()) return false;
    if (z.name[0] == 'z' || z.name[0] == 'Z') return false;  // trigger zones: zStairsMain01, zResetCellEnter...
    std::string l = z.name;
    for (auto& c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (const char* bad : {"camera", "navmesh", "sound", "block", "outdoor"})
        if (l.find(bad) != std::string::npos) return false;
    return true;
}

std::vector<Shape> Shapes() {
    std::vector<Shape> out;
    for (auto& z : world::Zones())
        if (RoomZone(z))
            for (auto& s : z.shapes) out.push_back({z.name, s});
    return out;
}

// The rooms around p, nearest first (one entry per room), same storey (|dy| < 1.6), within maxD.
std::vector<std::pair<float, std::string>> Near(const std::vector<Shape>& shapes, const world::Vec3& p, float maxD) {
    std::map<std::string, float> best;
    for (auto& s : shapes) {
        if (std::fabs(s.pos.y - p.y) > 1.6f) continue;
        float d = std::hypot(s.pos.x - p.x, s.pos.z - p.z);
        if (d > maxD) continue;
        auto it = best.find(s.room);
        if (it == best.end() || d < it->second) best[s.room] = d;
    }
    std::vector<std::pair<float, std::string>> v;
    for (auto& [r, d] : best) v.push_back({d, r});
    std::sort(v.begin(), v.end());
    return v;
}

}  // namespace

std::string RoomOf(const world::Vec3& p) {
    auto n = Near(Shapes(), p, 8.0f);
    return n.empty() ? std::string() : n[0].second;
}

std::string Family(const std::string& devName) {
    std::string n = devName.rfind("sl", 0) == 0 ? devName.substr(2) : devName;
    // Known phase prefixes first, else the first capitalised word.
    for (const char* f : {"NoMemory", "Lost", "Reset", "Memory"})
        if (n.rfind(f, 0) == 0) return f;
    size_t i = 1;
    while (i < n.size() && !isupper(static_cast<unsigned char>(n[i]))) ++i;
    return n.substr(0, i);
}

std::vector<Door> Plan(const world::Vec3& from, const world::Vec3& to, const std::vector<std::string>& prefer,
                       const std::vector<std::string>& known) {
    auto shapes = Shapes();
    auto a = Near(shapes, from, 8.0f), b = Near(shapes, to, 8.0f);
    if (a.empty() || b.empty() || a[0].second == b[0].second) return {};
    const std::string start = a[0].second, goal = b[0].second;
    // Edges: a door point joins every room within 2 m of it (else its two nearest within 4 m). Corridors are covered
    // by several overlapping zones (05K: "Upstairs", "Corridor + StairsBis" at 0.4 / 0.5 m of the big room's door,
    // "Big room" at 1.6 m): joining only the two nearest linked the corridor to itself.
    std::map<std::string, std::vector<std::pair<std::string, Door>>> adj;
    for (auto& act : world::Interactions()) {
        if (act.name.rfind("sl", 0) != 0 || act.name.find("Door") == std::string::npos) continue;
        auto n = Near(shapes, act.pos, 4.0f);
        if (n.size() < 2) continue;
        size_t k = 2;
        while (k < n.size() && n[k].first <= 2.0f) ++k;
        Door d{act.name, act.pos};
        for (size_t i = 0; i < k; ++i)
            for (size_t j = 0; j < k; ++j)
                if (i != j) adj[n[i].second].push_back({n[j].second, d});
    }
    // Preferred families first: breadth-first then takes them when routes are equally short.
    auto rank = [&](const Door& d) {
        if (std::find(known.begin(), known.end(), d.name.rfind("sl", 0) == 0 ? d.name.substr(2) : d.name) !=
            known.end())
            return -1;
        auto it = std::find(prefer.begin(), prefer.end(), Family(d.name));
        return it == prefer.end() ? int(prefer.size()) : int(it - prefer.begin());
    };
    for (auto& [room, edges] : adj)
        std::stable_sort(edges.begin(), edges.end(),
                         [&](const auto& x, const auto& y) { return rank(x.second) < rank(y.second); });
    // Breadth-first: fewest doors.
    std::map<std::string, std::pair<std::string, Door>> prev;
    std::set<std::string> seen{start};
    std::queue<std::string> q;
    q.push(start);
    while (!q.empty()) {  // every reachable room (the nearest one to the target may be needed below)
        std::string r = q.front();
        q.pop();
        for (auto& [next, door] : adj[r])
            if (seen.insert(next).second) {
                prev[next] = {r, door};
                q.push(next);
            }
    }
    // The target's room is not behind any door (zones open onto each other: 05K "Corridor + stairs" at the stair
    // head, no door): go to the reachable room nearest the target instead.
    std::string end = goal;
    if (!seen.count(goal)) {
        float bd = 1e9f;
        end.clear();
        for (auto& s : shapes) {
            if (!seen.count(s.room) || std::fabs(s.pos.y - to.y) > 1.6f) continue;
            float d = std::hypot(s.pos.x - to.x, s.pos.z - to.z);
            if (d < bd) bd = d, end = s.room;
        }
        if (end.empty() || end == start) {
            LOG("rooms: no door route from '%s' to '%s'", start.c_str(), goal.c_str());
            return {};
        }
        LOG("rooms: '%s' not behind a door; going to '%s' (%.1f m from the target)", goal.c_str(), end.c_str(), bd);
    }
    std::vector<Door> path;
    for (std::string r = end; r != start; r = prev[r].first) path.push_back(prev[r].second);
    std::reverse(path.begin(), path.end());
    std::string names;
    for (auto& d : path) names += " '" + d.name + "'";
    LOG("rooms: '%s' -> '%s' through%s", start.c_str(), end.c_str(), names.c_str());
    return path;
}

world::Vec3 GoalOnStorey(const world::Vec3& me, const world::Vec3& target) {
    if (std::fabs(target.y - me.y) <= 2.2f) return target;
    world::Vec3 goal = target;
    float bd = 1e9f;
    for (auto& z : world::Zones()) {
        std::string l = z.name;
        for (auto& c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (l.find("stair") == std::string::npos || z.shapes.size() > 3) continue;
        for (auto& s : z.shapes) {
            float d = std::hypot(s.x - me.x, s.z - me.z);
            if (std::fabs(s.y - me.y) < 1.6f && d < bd) bd = d, goal = s;
        }
    }
    return goal;
}

void DumpGraph() {
    auto shapes = Shapes();
    for (auto& act : world::Interactions()) {
        if (act.name.rfind("sl", 0) != 0 || act.name.find("Door") == std::string::npos) continue;
        auto n = Near(shapes, act.pos, 4.0f);
        std::string rs;
        for (auto& [d, r] : n) rs += " '" + r + "' " + std::to_string(int(d * 10) / 10.0).substr(0, 3);
        LOG("rooms: door %s (%.1f, %.1f, %.1f):%s", act.name.c_str(), act.pos.x, act.pos.y, act.pos.z, rs.c_str());
    }
}

}  // namespace dbha::rooms
