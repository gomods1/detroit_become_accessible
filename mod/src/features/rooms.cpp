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

std::vector<Door> Plan(const world::Vec3& from, const world::Vec3& to, const std::vector<std::string>& prefer) {
    auto shapes = Shapes();
    auto a = Near(shapes, from, 8.0f), b = Near(shapes, to, 8.0f);
    if (a.empty() || b.empty() || a[0].second == b[0].second) return {};
    const std::string start = a[0].second, goal = b[0].second;
    // Edges: each door point joins its two nearest different rooms (within 4 m).
    std::map<std::string, std::vector<std::pair<std::string, Door>>> adj;
    for (auto& act : world::Interactions()) {
        if (act.name.rfind("sl", 0) != 0 || act.name.find("Door") == std::string::npos) continue;
        auto n = Near(shapes, act.pos, 4.0f);
        if (n.size() < 2) continue;
        Door d{act.name, act.pos};
        adj[n[0].second].push_back({n[1].second, d});
        adj[n[1].second].push_back({n[0].second, d});
    }
    // Preferred families first: breadth-first then takes them when routes are equally short.
    auto rank = [&](const Door& d) {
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
    while (!q.empty() && !seen.count(goal)) {
        std::string r = q.front();
        q.pop();
        for (auto& [next, door] : adj[r])
            if (seen.insert(next).second) {
                prev[next] = {r, door};
                q.push(next);
            }
    }
    if (!seen.count(goal)) {
        LOG("rooms: no door route from '%s' to '%s'", start.c_str(), goal.c_str());
        return {};
    }
    std::vector<Door> path;
    for (std::string r = goal; r != start; r = prev[r].first) path.push_back(prev[r].second);
    std::reverse(path.begin(), path.end());
    std::string names;
    for (auto& d : path) names += " '" + d.name + "'";
    LOG("rooms: '%s' -> '%s' through%s", start.c_str(), goal.c_str(), names.c_str());
    return path;
}

}  // namespace dbha::rooms
