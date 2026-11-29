#include "features/rooms.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "core/log.h"

namespace dbha::rooms {
namespace {

struct Shape {
    std::string room;
    world::Vec3 pos;
};

// A door: its engine door points (05K: one on each side, "...Door01A" in the corridor, "...Door01B" in the room) and
// the rooms it joins.
struct Gate {
    Door a, b;           // the two side points (b.name empty for a lone door point)
    world::Vec3 mid;     // between them
    float nx = 0, nz = 0;  // unit vector from b toward a (the side a faces)
    std::string roomA, roomB;
    std::set<std::string> rooms;
    float cost = 2.0f;   // going through it, on top of the walk
    bool Paired() const { return !b.name.empty(); }
};

struct Graph {
    std::vector<Shape> shapes;
    std::vector<Gate> gates;
};

bool RoomZone(const world::Zone& z) {
    if (z.shapes.size() < 4 || z.name.size() < 2) return false;
    // Trigger zones: zStairsMain01, zResetCellEnter, ZSoundExtIntro ('z' + a capital). Not "Zlatko's room" (05K: it
    // was dropped as a trigger zone until 2026-11-29, so the storeroom's door 04 led nowhere).
    if ((z.name[0] == 'z' || z.name[0] == 'Z') && isupper(static_cast<unsigned char>(z.name[1]))) return false;
    std::string l = z.name;
    for (auto& c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (const char* bad : {"camera", "navmesh", "sound", "block", "outdoor"})
        if (l.find(bad) != std::string::npos) return false;
    return true;
}

float Flat(const world::Vec3& a, const world::Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

std::vector<Door> DoorPoints() {
    std::vector<Door> out;
    for (auto& act : world::Interactions())
        if (act.name.rfind("sl", 0) == 0 && act.name.find("Door") != std::string::npos) out.push_back({act.name, act.pos});
    return out;
}

bool NearDoor(const std::vector<Door>& doors, const world::Vec3& p, float maxD) {
    for (auto& d : doors)
        if (std::fabs(d.pos.y - p.y) < 1.6f && Flat(d.pos, p) < maxD) return true;
    return false;
}

std::string FirstWord(const std::string& n) {
    std::string w;
    for (char c : n) {
        if (!isalnum(static_cast<unsigned char>(c))) break;
        w += char(std::tolower(static_cast<unsigned char>(c)));
    }
    return w;
}

// Room zones (05K dumps, 2026-11-29): each zone is a set of thin strips along walls or a corridor (shape centres plus
// points sampled inside each shape with the engine's own sampler). Fixes over the raw zones:
// - a zone with a shape at 4 or more door points is a door set, not a room ("Upstairs": a shape at every door of the
//   floor; it joined every room to every other and routes went through unrelated doors);
// - zones whose shapes come within 0.6 m of each other with no door point between, or that share their first word
//   (a second zone set: "Corridor + Stairs" / "Corridor + stairs" / "Corridor + StairsBis", "Basement" /
//   "Basement 2"), are one room.
std::vector<Shape> Shapes(const std::vector<Door>& doors) {
    struct Room {
        std::string name;
        std::vector<world::Vec3> centres, points;
    };
    std::vector<Room> rooms;
    for (auto& z : world::Zones(6)) {
        if (!RoomZone(z)) continue;
        int atDoors = 0;
        for (auto& s : z.shapes) atDoors += NearDoor(doors, s, 0.55f);
        if (atDoors >= 4) continue;
        auto it = std::find_if(rooms.begin(), rooms.end(), [&](const Room& r) { return r.name == z.name; });
        if (it == rooms.end()) it = rooms.insert(rooms.end(), Room{z.name, {}, {}});
        it->centres.insert(it->centres.end(), z.shapes.begin(), z.shapes.end());
        it->points.insert(it->points.end(), z.shapes.begin(), z.shapes.end());
        it->points.insert(it->points.end(), z.samples.begin(), z.samples.end());
    }
    std::vector<size_t> parent(rooms.size());
    for (size_t i = 0; i < parent.size(); ++i) parent[i] = i;
    auto root = [&](size_t i) {
        while (parent[i] != i) i = parent[i];
        return i;
    };
    for (size_t i = 0; i < rooms.size(); ++i)
        for (size_t j = i + 1; j < rooms.size(); ++j) {
            if (root(i) == root(j)) continue;
            bool join = FirstWord(rooms[i].name) == FirstWord(rooms[j].name);
            for (auto& p : rooms[i].centres) {
                if (join) break;
                for (auto& q : rooms[j].centres) {
                    if (std::fabs(p.y - q.y) > 1.6f || Flat(p, q) > 0.6f) continue;
                    world::Vec3 mid{(p.x + q.x) / 2, (p.y + q.y) / 2, (p.z + q.z) / 2};
                    if (!NearDoor(doors, mid, 1.0f)) join = true;
                    if (join) break;
                }
            }
            if (join) parent[root(j)] = root(i);
        }
    std::vector<Shape> out;
    for (size_t i = 0; i < rooms.size(); ++i)
        for (auto& s : rooms[i].points) out.push_back({rooms[root(i)].name, s});
    return out;
}

// The rooms around p, nearest first (one entry per room), same storey (|dy| < 1.6), within maxD.
std::vector<std::pair<float, std::string>> Near(const std::vector<Shape>& shapes, const world::Vec3& p, float maxD) {
    std::map<std::string, float> best;
    for (auto& s : shapes) {
        if (std::fabs(s.pos.y - p.y) > 1.6f) continue;
        float d = Flat(s.pos, p);
        if (d > maxD) continue;
        auto it = best.find(s.room);
        if (it == best.end() || d < it->second) best[s.room] = d;
    }
    std::vector<std::pair<float, std::string>> v;
    for (auto& [r, d] : best) v.push_back({d, r});
    std::sort(v.begin(), v.end());
    return v;
}

std::string Nearest(const std::vector<Shape>& shapes, const world::Vec3& p, float maxD) {
    auto n = Near(shapes, p, maxD);
    return n.empty() ? std::string() : n[0].second;
}

// Doors: door points paired by name ("...01A" + "...01B"); a pair joins the room 0.8 m out on its A side and the one
// 0.8 m out on its B side (05K: every door classified right this way; the nearest rooms to the door points
// themselves mixed up corridor and storeroom, both 0.5 m away). A lone door point joins every room within 2 m (else
// its two nearest within 4 m).
Graph Build() {
    Graph g;
    auto doors = DoorPoints();
    g.shapes = Shapes(doors);
    std::vector<bool> used(doors.size(), false);
    for (size_t i = 0; i < doors.size(); ++i) {
        if (used[i]) continue;
        used[i] = true;
        Gate gate;
        gate.a = doors[i];
        const std::string& n = doors[i].name;
        if (!n.empty() && (n.back() == 'A' || n.back() == 'B')) {
            std::string other = n.substr(0, n.size() - 1) + (n.back() == 'A' ? 'B' : 'A');
            for (size_t j = i + 1; j < doors.size(); ++j)
                if (!used[j] && doors[j].name == other && Flat(doors[j].pos, doors[i].pos) < 1.5f) {
                    used[j] = true;
                    gate.b = doors[j];
                    if (n.back() == 'B') std::swap(gate.a, gate.b);
                    break;
                }
        }
        if (gate.Paired()) {
            gate.mid = {(gate.a.pos.x + gate.b.pos.x) / 2, (gate.a.pos.y + gate.b.pos.y) / 2,
                        (gate.a.pos.z + gate.b.pos.z) / 2};
            float len = Flat(gate.a.pos, gate.b.pos);
            if (len > 0.05f) {
                gate.nx = (gate.a.pos.x - gate.b.pos.x) / len;
                gate.nz = (gate.a.pos.z - gate.b.pos.z) / len;
                world::Vec3 pa{gate.a.pos.x + gate.nx * 0.8f, gate.a.pos.y, gate.a.pos.z + gate.nz * 0.8f};
                world::Vec3 pb{gate.b.pos.x - gate.nx * 0.8f, gate.b.pos.y, gate.b.pos.z - gate.nz * 0.8f};
                gate.roomA = Nearest(g.shapes, pa, 3.0f);
                gate.roomB = Nearest(g.shapes, pb, 3.0f);
            }
            if (!gate.roomA.empty() && !gate.roomB.empty() && gate.roomA != gate.roomB) {
                gate.rooms = {gate.roomA, gate.roomB};
                g.gates.push_back(gate);
                continue;
            }
            gate.roomA.clear(), gate.roomB.clear();
        } else {
            gate.mid = gate.a.pos;
        }
        auto nr = Near(g.shapes, gate.mid, 4.0f);
        if (nr.size() < 2) continue;
        size_t k = 2;
        while (k < nr.size() && nr[k].first <= 2.0f) ++k;
        for (size_t r = 0; r < k; ++r) gate.rooms.insert(nr[r].second);
        g.gates.push_back(gate);
    }
    return g;
}

// The room p is in. Next to a door, the side of the door decides (05K, 2026-11-29: just through the storeroom's
// corridor door, Kara was "in the storeroom" by the nearest zone point and the plan opened another storeroom).
std::string RoomAt(const Graph& g, const world::Vec3& p) {
    const Gate* best = nullptr;
    float bd = 1.5f;
    for (auto& gate : g.gates) {
        if (gate.roomA.empty() || std::fabs(gate.mid.y - p.y) > 1.6f) continue;
        float d = Flat(gate.mid, p);
        if (d < bd) bd = d, best = &gate;
    }
    if (best) {
        float side = (p.x - best->mid.x) * best->nx + (p.z - best->mid.z) * best->nz;
        return side >= 0 ? best->roomA : best->roomB;
    }
    return Nearest(g.shapes, p, 8.0f);
}

// The gate's door point on the side facing `from` (the door search walks to it first).
Door Facing(const Gate& gate, const world::Vec3& from) {
    if (!gate.Paired()) return gate.a;
    return Flat(gate.a.pos, from) <= Flat(gate.b.pos, from) ? gate.a : gate.b;
}

std::string Bare(const std::string& n) { return n.rfind("sl", 0) == 0 ? n.substr(2) : n; }

}  // namespace

std::string RoomOf(const world::Vec3& p) { return RoomAt(Build(), p); }

bool StepOut(const world::Vec3& p, world::Vec3& out) {
    float bd = 1.2f;
    bool found = false;
    for (auto& d : DoorPoints()) {  // lone points too: the gates of the graph drop doors that join no rooms
        if (std::fabs(d.pos.y - p.y) > 1.6f) continue;
        float dist = Flat(d.pos, p);
        if (dist >= bd) continue;
        bd = dist;
        found = true;
        // Paired door: along its axis, on the player's side; a lone point: straight away from it.
        bool paired = false;
        const std::string& n = d.name;
        if (!n.empty() && (n.back() == 'A' || n.back() == 'B')) {
            std::string other = n.substr(0, n.size() - 1) + (n.back() == 'A' ? 'B' : 'A');
            for (auto& o : DoorPoints())
                if (o.name == other && Flat(o.pos, d.pos) < 1.5f && Flat(o.pos, d.pos) > 0.05f) {
                    float mx = (o.pos.x + d.pos.x) / 2, mz = (o.pos.z + d.pos.z) / 2;
                    float nx = d.pos.x - o.pos.x, nz = d.pos.z - o.pos.z, len = std::hypot(nx, nz);
                    nx /= len, nz /= len;
                    float side = (p.x - mx) * nx + (p.z - mz) * nz >= 0 ? 1.0f : -1.0f;
                    out = {mx + nx * side * 1.2f, p.y, mz + nz * side * 1.2f};
                    paired = true;
                    break;
                }
        }
        if (!paired) {
            float ax = p.x - d.pos.x, az = p.z - d.pos.z, len = std::hypot(ax, az);
            if (len < 0.05f) {
                found = false;  // on the point itself: no side to step to
                continue;
            }
            out = {d.pos.x + ax / len * 1.2f, p.y, d.pos.z + az / len * 1.2f};
        }
    }
    if (found) LOG("rooms: step out of the doorway at (%.2f, %.2f) to (%.2f, %.2f)", p.x, p.z, out.x, out.z);
    return found;
}

std::string Family(const std::string& devName) {
    std::string n = Bare(devName);
    // Known phase prefixes first, else the first capitalised word.
    for (const char* f : {"NoMemory", "Lost", "Reset", "Memory"})
        if (n.rfind(f, 0) == 0) return f;
    size_t i = 1;
    while (i < n.size() && !isupper(static_cast<unsigned char>(n[i]))) ++i;
    return n.substr(0, i);
}

std::vector<Door> Plan(const world::Vec3& from, const world::Vec3& to, const std::vector<std::string>& prefer,
                       const std::vector<std::string>& known, const std::vector<world::Vec3>& avoid) {
    Graph g = Build();
    const std::string start = RoomAt(g, from), goal = RoomAt(g, to);
    if (start.empty() || goal.empty() || start == goal) return {};
    // Doors already tried on this route are left out (one that did not open is not planned through again). Doors whose
    // own prompt was shown lately are the ones that act now; the families seen lately next (05K: one set of door
    // points per phase, "NoMemory..." / "Lost..." / "Reset...").
    std::vector<Gate> gates;
    for (auto& gate : g.gates) {
        bool skip = false;
        for (auto& v : avoid)
            for (const Door* d : {&gate.a, &gate.b})
                if (!d->name.empty() && Flat(v, d->pos) < 1.0f && std::fabs(v.y - d->pos.y) < 2.0f) skip = true;
        if (skip) continue;
        Gate x = gate;
        bool isKnown = false;
        for (const Door* d : {&gate.a, &gate.b})
            if (!d->name.empty() && std::find(known.begin(), known.end(), Bare(d->name)) != known.end()) isKnown = true;
        if (isKnown) x.cost = 0.5f;
        else if (!prefer.empty()) {
            auto it = std::find(prefer.begin(), prefer.end(), Family(gate.a.name));
            x.cost += it == prefer.end() ? 5.0f : 1.5f * float(it - prefer.begin());
        }
        gates.push_back(std::move(x));
    }
    // Shortest walk (Dijkstra over doors: walking distance plus a cost per door). Fewest doors alone (the first
    // version) took any door of a room covering several storerooms, often one in another part of it.
    const size_t n = gates.size();
    std::vector<float> dist(n, 1e9f);
    std::vector<int> prev(n, -1);
    std::vector<bool> done(n, false);
    for (size_t i = 0; i < n; ++i)
        if (gates[i].rooms.count(start)) dist[i] = Flat(from, gates[i].mid) + gates[i].cost;
    for (;;) {
        size_t i = n;
        for (size_t k = 0; k < n; ++k)
            if (!done[k] && dist[k] < 1e8f && (i == n || dist[k] < dist[i])) i = k;
        if (i == n) break;
        done[i] = true;
        for (size_t j = 0; j < n; ++j) {
            if (done[j]) continue;
            bool shared = false;
            for (auto& r : gates[i].rooms) shared = shared || gates[j].rooms.count(r);
            if (!shared) continue;
            float c = dist[i] + Flat(gates[i].mid, gates[j].mid) + gates[j].cost;
            if (c < dist[j]) dist[j] = c, prev[j] = int(i);
        }
    }
    std::set<std::string> reach;
    for (size_t i = 0; i < n; ++i)
        if (done[i]) reach.insert(gates[i].rooms.begin(), gates[i].rooms.end());
    // The target's room is not behind any door (zones open onto each other: 05K "Corridor + stairs" at the stair
    // head, no door): go to the reachable room nearest the target instead.
    std::string end = goal;
    if (!reach.count(goal)) {
        float bd = 1e9f;
        end.clear();
        for (auto& s : g.shapes) {
            if (!reach.count(s.room) || std::fabs(s.pos.y - to.y) > 1.6f) continue;
            float d = Flat(s.pos, to);
            if (d < bd) bd = d, end = s.room;
        }
        if (end.empty() || end == start) {
            LOG("rooms: no door route from '%s' to '%s'", start.c_str(), goal.c_str());
            return {};
        }
        LOG("rooms: '%s' not behind a door; going to '%s' (%.1f m from the target)", goal.c_str(), end.c_str(), bd);
    }
    int last = -1;
    float best = 1e9f;
    for (size_t i = 0; i < n; ++i)
        if (done[i] && gates[i].rooms.count(end) && dist[i] + Flat(gates[i].mid, to) < best)
            best = dist[i] + Flat(gates[i].mid, to), last = int(i);
    std::vector<int> order;
    for (int i = last; i >= 0; i = prev[i]) order.push_back(i);
    std::reverse(order.begin(), order.end());
    std::vector<Door> path;
    world::Vec3 at = from;
    for (int i : order) {
        path.push_back(Facing(gates[i], at));
        at = gates[i].mid;
    }
    std::string names;
    for (auto& d : path) names += " '" + d.name + "'";
    LOG("rooms: '%s' -> '%s' through%s (%.1f m)", start.c_str(), end.c_str(), names.c_str(), best);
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
    Graph g = Build();
    std::set<std::string> names;
    for (auto& s : g.shapes) names.insert(s.room);
    std::string all;
    for (auto& r : names) all += " '" + r + "'";
    LOG("rooms: rooms%s", all.c_str());
    for (auto& gate : g.gates) {
        std::string rs;
        for (auto& r : gate.rooms) rs += " '" + r + "'";
        LOG("rooms: door %s%s%s (%.1f, %.1f, %.1f)%s:%s", gate.a.name.c_str(), gate.Paired() ? " / " : "",
            gate.b.name.c_str(), gate.mid.x, gate.mid.y, gate.mid.z, gate.roomA.empty() ? " (by distance)" : "",
            rs.c_str());
    }
    world::Pose me;
    if (world::PlayerPose(me)) LOG("rooms: player in '%s'", RoomAt(g, me.pos).c_str());
}

}  // namespace dbha::rooms
