#include "features/trail.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <queue>

#include "core/log.h"
#include "game/uiframe.h"

namespace dbha::trail {
namespace {

struct Crumb {
    world::Vec3 p;
    int seg;  // crumbs of one segment were walked in a row (a jump - cutscene, load - starts a new one)
};

std::mutex g_mu;
std::vector<Crumb> g_crumbs;
int g_seg = 0;

constexpr float kSpacing = 0.6f;   // metres between crumbs
constexpr float kJump = 3.0f;      // more than this between two samples: teleported, not walked
constexpr size_t kMax = 4000;

float Dist(const world::Vec3& a, const world::Vec3& b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
float HDist(const world::Vec3& a, const world::Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

void Frame(void*) {
    static DWORD last = 0;
    DWORD now = GetTickCount();
    if (now - last < 150) return;
    last = now;
    world::Pose me;
    if (!world::PlayerPose(me)) return;
    std::lock_guard lk(g_mu);
    if (!g_crumbs.empty()) {
        float d = Dist(g_crumbs.back().p, me.pos);
        if (d < kSpacing) return;
        if (d > kJump) ++g_seg;
    }
    g_crumbs.push_back({me.pos, g_seg});
    if (g_crumbs.size() > kMax) g_crumbs.erase(g_crumbs.begin(), g_crumbs.begin() + kMax / 4);
}

}  // namespace

void Init() { uiframe::On(Frame); }

void Reset() {
    std::lock_guard lk(g_mu);
    g_crumbs.clear();
    ++g_seg;
}

std::vector<world::Vec3> Route(const world::Vec3& from, const world::Vec3& target) {
    std::vector<Crumb> c;
    {
        std::lock_guard lk(g_mu);
        c = g_crumbs;
    }
    size_t n = c.size();
    if (n < 2) return {};
    // Links: consecutive crumbs of a segment (walked), and crumbs close together on the same level (paths crossing).
    std::vector<std::vector<std::pair<size_t, float>>> adj(n);
    for (size_t i = 0; i + 1 < n; ++i)
        if (c[i].seg == c[i + 1].seg) {
            float d = Dist(c[i].p, c[i + 1].p);
            adj[i].push_back({i + 1, d});
            adj[i + 1].push_back({i, d});
        }
    for (size_t i = 0; i < n; ++i)
        for (size_t j = i + 2; j < n; ++j)
            if (HDist(c[i].p, c[j].p) < 0.9f && std::fabs(c[i].p.y - c[j].p.y) < 0.4f) {
                float d = Dist(c[i].p, c[j].p);
                adj[i].push_back({j, d});
                adj[j].push_back({i, d});
            }
    // Multi-source Dijkstra from the crumbs near the player (same storey).
    std::vector<float> dist(n, 1e30f);
    std::vector<size_t> prev(n, SIZE_MAX);
    using QE = std::pair<float, size_t>;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
    for (size_t i = 0; i < n; ++i)
        if (HDist(c[i].p, from) < 2.5f && std::fabs(c[i].p.y - from.y) < 1.0f) {
            dist[i] = HDist(c[i].p, from);
            q.push({dist[i], i});
        }
    while (!q.empty()) {
        auto [d, i] = q.top();
        q.pop();
        if (d > dist[i]) continue;
        for (auto [j, w] : adj[i])
            if (d + w < dist[j]) {
                dist[j] = d + w;
                prev[j] = i;
                q.push({dist[j], j});
            }
    }
    // Goal: a reached crumb near the target on its storey (targets sit up to ~1.3 m above their floor), closer to
    // it than the player is.
    float here = HDist(from, target) + (std::fabs(from.y - target.y) > 2.2f ? 100.0f : 0.0f);
    size_t best = SIZE_MAX;
    float bestCost = 1e30f;
    for (size_t i = 0; i < n; ++i) {
        if (dist[i] >= 1e30f) continue;
        float h = HDist(c[i].p, target), dy = target.y - c[i].p.y;
        if (h > 3.0f || dy < -1.0f || dy > 2.2f || h >= here) continue;
        float cost = dist[i] + h * 2;
        if (cost < bestCost) bestCost = cost, best = i;
    }
    if (best == SIZE_MAX) {
        LOG("trail: no route over %zu crumbs", n);
        return {};
    }
    std::vector<world::Vec3> path;
    for (size_t i = best; i != SIZE_MAX; i = prev[i]) path.push_back(c[i].p);
    std::reverse(path.begin(), path.end());
    // Thin out to ~1.2 m steps (the steering corrects between them).
    std::vector<world::Vec3> out;
    for (auto& p : path)
        if (out.empty() || Dist(out.back(), p) >= 1.2f) out.push_back(p);
    if (Dist(out.back(), path.back()) > 0.1f) out.push_back(path.back());
    LOG("trail: route of %zu points (%.1f m) over %zu crumbs", out.size(), dist[best], n);
    return out;
}

}  // namespace dbha::trail
