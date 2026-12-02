#include "game/world.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/hooks.h"
#include "core/log.h"

namespace dbha::world {
namespace {

constexpr uintptr_t kRvaClassTable = 0x2a149c0;   // ClassDesc table pointer (FUN_1405665b0)
constexpr uintptr_t kRvaGameConfig = 0x2a177b0;   // GS_GAME_CONFIG service (FUN_1407a6600)

template <class T>
bool Rd(uintptr_t a, T& out) {
    if (a < 0x10000) return false;
    __try {
        memcpy(&out, reinterpret_cast<const void*>(a), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t P(uintptr_t a) {
    uintptr_t v = 0;
    return Rd(a, v) ? v : 0;
}

uint32_t U(uintptr_t a) {
    uint32_t v = 0;
    return Rd(a, v) ? v : 0;
}

bool ReadStr(uintptr_t a, std::string& out) {
    char buf[96];
    __try {
        for (int i = 0; i < 95; ++i) {
            buf[i] = reinterpret_cast<const char*>(a)[i];
            if (!buf[i]) break;
        }
        buf[95] = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    out = buf;
    return true;
}

uintptr_t ClassDesc(uint32_t cid) {
    uintptr_t t = P(hooks::Base() + kRvaClassTable);
    if (!t) return 0;
    uintptr_t b = t + (cid / 1000) * 0x10;
    if (cid % 1000 >= U(b)) return 0;
    return P(P(b + 8) + (cid % 1000) * 8);
}

// FUN_1408b11e0: entity -> scene node
uintptr_t NodeOf(uintptr_t ent) {
    uintptr_t h = P(ent + 0x5c8);
    if (!h || !((U(h) >> 21) & 1)) return 0;
    uintptr_t o = P(h + 0x30);
    uintptr_t t = o ? P(o + 0x148) : 0;
    return t ? P(t + 0x30) : 0;
}

}  // namespace

bool EntityPose(uintptr_t ent, Pose& out) {
    uintptr_t n = NodeOf(ent);
    float m[16];
    if (!n || !Rd(n + 0x80, m)) return false;
    out.pos = {m[12], m[13], m[14]};
    float len = std::sqrt(m[8] * m[8] + m[10] * m[10]);
    if (len > 1e-4f) {
        out.fx = m[8] / len;
        out.fz = m[10] / len;
    }
    float full = std::sqrt(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
    out.fy = full > 1e-4f ? m[9] / full : 0;
    return std::isfinite(out.pos.x) && std::isfinite(out.pos.z);
}

uintptr_t GameConfig() {
    uintptr_t gc = P(hooks::Base() + kRvaGameConfig);
    return gc ? P(gc + 0x160) : 0;
}

bool PlayerPose(Pose& out, uintptr_t* playerEntity) {
    uintptr_t gc = P(hooks::Base() + kRvaGameConfig);
    uintptr_t inst = gc ? P(gc + 0x160) : 0;
    if (!inst) return false;
    uint32_t i = U(inst + 0x760);
    if (i >= 4) return false;
    uintptr_t rec = P(inst + 0x248 + i * 0x150);
    if (!rec || !((U(rec) >> 21) & 1)) return false;
    uintptr_t ent = P(rec + 0x30);
    if (!ent) return false;
    if (playerEntity) *playerEntity = ent;
    return EntityPose(ent, out);
}

void LogPlayers() {
    uintptr_t gc = P(hooks::Base() + kRvaGameConfig);
    uintptr_t inst = gc ? P(gc + 0x160) : 0;
    if (!inst) {
        LOG("players: no instance");
        return;
    }
    LOG("players: current index %u", U(inst + 0x760));
    for (uint32_t i = 0; i < 4; ++i) {
        uintptr_t rec = P(inst + 0x248 + i * 0x150);
        uintptr_t ent = rec && ((U(rec) >> 21) & 1) ? P(rec + 0x30) : 0;
        std::string name;
        if (rec) ReadStr(P(P(rec + 0x20)), name);
        Pose p;
        bool ok = ent && EntityPose(ent, p);
        LOG("players: %u rec %p ent %p '%s' pos %s (%.2f, %.2f, %.2f) node %p", i, (void*)rec, (void*)ent,
            name.c_str(), ok ? "ok" : "none", p.pos.x, p.pos.y, p.pos.z, (void*)(ent ? NodeOf(ent) : 0));
    }
}

std::vector<Interaction> Interactions() {
    std::vector<Interaction> out;
    uintptr_t m = P(hooks::Base() + 0x2b43fc0);  // ACTION3D_MANAGER
    if (!m) return out;
    uintptr_t arr = P(m + 0x18);
    uint32_t n = U(m + 0x20) >> 1;  // engine arrays store count << 1
    for (uint32_t i = 0; i < n && i < 64; ++i) {
        uintptr_t c = P(arr + 8 * i);
        int k = 0;
        for (uintptr_t gr = c ? P(c + 0xb0) : 0; gr && k < 64; gr = P(gr + 0x10), ++k) {
            int j = 0;
            for (uintptr_t a = P(gr + 0x78); a && j < 512; a = P(a + 0x10), ++j) {
                Interaction it;
                uintptr_t rec = P(a + 0x190);
                uintptr_t ent = 0;
                if (rec) {
                    ReadStr(P(P(rec + 0x20)), it.name);
                    if ((U(rec) >> 21) & 1) ent = P(rec + 0x30);
                }
                if (it.name.rfind("local CATT", 0) == 0) continue;  // the engine's own movement actions
                Pose p;
                bool havePos = ent && EntityPose(ent, p);
                uint8_t computed = 0;
                if (Rd(a + 0x574, computed) && computed == 1) {
                    float v[3];
                    if (Rd(a + 0x590, v)) {
                        p.pos = {v[0], v[1], v[2]};
                        havePos = true;
                    }
                }
                if (!havePos) continue;
                it.pos = p.pos;
                uint32_t fl = U(a + 0x570);
                it.visible = fl & 2;
                it.interactive = fl & 1;
                uintptr_t cfg = P(a + 0x560);
                if (cfg) ReadStr(P(cfg + 0xa0), it.label);
                out.push_back(std::move(it));
            }
        }
    }
    return out;
}

bool CameraPose(Pose& out) {
    for (auto& e : Instances(kScriptLocator)) {
        if (e.name.rfind("CAMERA_DIRECTOR", 0) != 0) continue;
        Pose p;
        if (!EntityPose(e.object, p)) return false;
        out.pos = p.pos;
        out.fx = -p.fx;
        out.fz = -p.fz;
        out.fy = -p.fy;
        return true;
    }
    return false;
}

namespace {
// Live records of a class (rec+0x30 = object, rec+0x20 -> name).
std::vector<uintptr_t> Records(uint32_t cid) {
    std::vector<uintptr_t> recs;
    uintptr_t ds = ClassDesc(cid);
    if (!ds) return recs;
    uintptr_t arr = P(ds + 0x200);
    uint32_t n = U(ds + 0x208);
    if (!arr || n > 4096) return recs;
    for (uint32_t j = 0; j < n; ++j) {
        uintptr_t start = P(arr + j * 8);
        for (uintptr_t link : {uintptr_t(0x10), uintptr_t(0x18)}) {
            int guard = 0;
            for (uintptr_t r = start; r && guard < 4096; r = P(r + link), ++guard)
                if (r != start || link == 0x10) recs.push_back(r);
        }
    }
    std::sort(recs.begin(), recs.end());
    recs.erase(std::unique(recs.begin(), recs.end()), recs.end());
    return recs;
}
}  // namespace

// Shape virtuals (FUN_1408ccc90): +0x3d8 float area(shape), +0x3d0 void randomPoint(shape, float out[3], 1) in world
// coordinates. SEH-guarded: a zone freed by a level change must not take the game down.
bool ShapeArea(uintptr_t shape, float& area) {
    __try {
        uintptr_t vt = *reinterpret_cast<uintptr_t*>(shape);
        auto fn = *reinterpret_cast<float(__fastcall**)(uintptr_t)>(vt + 0x3d8);
        area = fn(shape);
        return std::isfinite(area);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ShapePoint(uintptr_t shape, Vec3& out) {
    __try {
        uintptr_t vt = *reinterpret_cast<uintptr_t*>(shape);
        auto fn = *reinterpret_cast<void(__fastcall**)(uintptr_t, float*, int)>(vt + 0x3d0);
        float buf[8] = {};
        fn(shape, buf, 1);
        out = {buf[0], buf[1], buf[2]};
        return std::isfinite(buf[0]) && std::isfinite(buf[1]) && std::isfinite(buf[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::vector<Zone> Zones(int samplesPerShape) {
    std::vector<Zone> out;
    for (uintptr_t r : Records(kScriptZone)) {
        if (!((U(r) >> 21) & 1)) continue;
        Zone z;
        uintptr_t obj = P(r + 0x30);
        if (!obj || !ReadStr(P(P(r + 0x20)), z.name)) continue;
        // Shapes: list at obj+0x958 {+0 rec, +0x10 next}; rec+0x30 shape; shape+0x148 handle (bit 29 = resolved)
        // -> +0x30 scene node, world matrix at +0x80 (FUN_1408ccc90 / FUN_1401b1a90; verified 2026-11-27).
        float sx = 0, sy = 0, sz = 0;
        int guard = 0;
        for (uintptr_t n = P(obj + 0x958); n && guard < 64; n = P(n + 0x10), ++guard) {
            uintptr_t shape = P(P(n) + 0x30);
            uintptr_t h = shape ? P(shape + 0x148) : 0;
            if (!h || !((U(h) >> 29) & 1)) continue;
            uintptr_t node = P(h + 0x30);
            float m[16];
            if (!node || !Rd(node + 0x80, m) || !std::isfinite(m[12])) continue;
            Vec3 c{m[12], m[13], m[14]};
            z.shapes.push_back(c);
            z.sizes.push_back({std::hypot(m[0], m[1], m[2]), std::hypot(m[4], m[5], m[6]), std::hypot(m[8], m[9], m[10])});
            if (samplesPerShape > 0) {
                float area = 0;
                z.areas.push_back(ShapeArea(shape, area) ? area : 0.0f);
                for (int k = 0; k < samplesPerShape; ++k) {
                    Vec3 sp;
                    if (ShapePoint(shape, sp)) z.samples.push_back(sp);
                }
            }
            sx += c.x, sy += c.y, sz += c.z;
        }
        if (z.shapes.empty()) continue;
        float k = 1.0f / float(z.shapes.size());
        z.center = {sx * k, sy * k, sz * k};
        out.push_back(std::move(z));
    }
    return out;
}

std::vector<Entity> Instances(uint32_t cid) {
    std::vector<Entity> out;
    uintptr_t ds = ClassDesc(cid);
    if (!ds) return out;
    uintptr_t arr = P(ds + 0x200);
    uint32_t n = U(ds + 0x208);
    if (!arr || n > 4096) return out;
    // Each array slot holds one end of a doubly linked chain (+0x10 / +0x18): walk both ways (verified 2026-11-25:
    // Connor's record is only reachable through +0x18).
    std::vector<uintptr_t> recs;
    for (uint32_t j = 0; j < n; ++j) {
        uintptr_t start = P(arr + j * 8);
        for (uintptr_t link : {uintptr_t(0x10), uintptr_t(0x18)}) {
            int guard = 0;
            for (uintptr_t r = start; r && guard < 4096; r = P(r + link), ++guard) {
                if (r != start || link == 0x10) recs.push_back(r);
            }
        }
    }
    std::sort(recs.begin(), recs.end());
    recs.erase(std::unique(recs.begin(), recs.end()), recs.end());
    {
        for (uintptr_t r : recs) {
            if (!((U(r) >> 21) & 1)) continue;
            Entity e;
            e.classId = cid;
            e.object = P(r + 0x30);
            if (!e.object || !ReadStr(P(P(r + 0x20)), e.name)) continue;
            Pose p;
            if (!EntityPose(e.object, p)) continue;
            e.pos = p.pos;
            out.push_back(std::move(e));
        }
    }
    return out;
}

}  // namespace dbha::world

namespace dbha::world {
namespace {

uintptr_t Director() {
    uintptr_t ds = ClassDesc(0x106c);  // CAMERA_DIRECTOR
    if (!ds) return 0;
    uintptr_t arr = P(ds + 0x200);
    uint32_t n = U(ds + 0x208);
    if (!arr || n > 4096) return 0;
    for (uint32_t j = 0; j < n; ++j) {
        uintptr_t start = P(arr + j * 8);
        for (uintptr_t link : {uintptr_t(0x10), uintptr_t(0x18)}) {
            int guard = 0;
            for (uintptr_t r = start; r && guard < 64; r = P(r + link), ++guard)
                if (((U(r) >> 21) & 1) && P(r + 0x30)) return P(r + 0x30);
        }
    }
    return 0;
}

}  // namespace

int CinematicCameraLayers() {
    uintptr_t dir = Director();
    if (!dir) return -1;
    int set = 0;
    for (int i = 0; i < 4; ++i)
        if (P(dir + 0x530 + i * 0x78 + 0x10)) ++set;
    return set;
}

int GameplayCameraInput() {
    uintptr_t dir = Director();
    if (!dir) return -1;
    return (U(dir + 0x894) & 0xff) ? 1 : 0;
}

}  // namespace dbha::world
