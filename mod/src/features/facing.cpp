#include "features/facing.h"

#include <windows.h>

#include <atomic>
#include <algorithm>
#include <cmath>
#include <thread>

#include "core/input.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"

namespace dbha::facing {
namespace {

std::atomic<int> g_job{0};
std::atomic<int> g_busy{0};

// Signed horizontal angle (degrees, positive = right) from the camera's view direction to the target.
bool AngleTo(const world::Vec3& t, float& deg, float& pitchDeg) {
    world::Pose c;
    if (!world::CameraPose(c)) return false;
    float vx = t.x - c.pos.x, vy = t.y - c.pos.y, vz = t.z - c.pos.z;
    float fwd = vx * c.fx + vz * c.fz;
    float right = vx * -c.fz + vz * c.fx;
    deg = std::atan2(right, fwd) * 57.29578f;
    float h = std::sqrt(vx * vx + vz * vz);
    float want = std::atan2(vy, h) * 57.29578f;  // + = target above the camera
    float have = std::asin(std::max(-1.0f, std::min(1.0f, c.fy))) * 57.29578f;
    pitchDeg = want - have;
    return true;
}

void MouseDy(int dy) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dy = dy;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &in, sizeof in);
}

void MouseDx(int dx) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &in, sizeof in);
}

void RunBody(int job, world::Vec3 target);
void Run(int job, world::Vec3 target) {
    ++g_busy;
    RunBody(job, target);
    --g_busy;
}

void RunBody(int job, world::Vec3 target) {
    // About 24 mouse counts per degree at the default sensitivity (measured 2026-11-25); the loop corrects anyway.
    // The camera's pitch (and in places its yaw) is clamped: looking down at a desk item 1 m away stops 8 degrees
    // short (03C police station, 2026-11-28: pitch error stuck at -8.3 while pushed 60 times). An axis pushed 6
    // times in a row without its error shrinking by 0.15 degrees is at its limit and counts as done (a camera still
    // swinging after a walk makes the error grow for a few steps, then shrink: that resets the count).
    float lastYaw = 1e9f, lastPitch = 1e9f;
    int yawFlat = 0, pitchFlat = 0;
    bool yawStuck = false, pitchStuck = false;
    for (int i = 0; i < 60 && g_job == job; ++i) {
        if (!input::GameInFront()) {
            LOG("facing: game not in front, stopped");
            break;
        }
        float deg, pitch;
        if (!AngleTo(target, deg, pitch)) {
            LOG("facing: no camera / player pose, stopped");
            break;
        }
        // Pitch: aim a little below the target point (the camera looks over the character's shoulder); mouse up
        // (negative dy) looks up (verified 2026-11-25).
        yawFlat = std::fabs(deg) >= 4 && std::fabs(lastYaw) - std::fabs(deg) < 0.15f ? yawFlat + 1 : 0;
        pitchFlat = std::fabs(pitch) >= 6 && std::fabs(lastPitch) - std::fabs(pitch) < 0.15f ? pitchFlat + 1 : 0;
        if (yawFlat >= 6) yawStuck = true;
        if (pitchFlat >= 6) pitchStuck = true;
        lastYaw = deg;
        lastPitch = pitch;
        bool yawOk = std::fabs(deg) < 4 || yawStuck, pitchOk = std::fabs(pitch) < 6 || pitchStuck;
        if (yawOk && pitchOk) {
            LOG("facing: done after %d steps (yaw err %.1f%s, pitch err %.1f%s)", i, deg, yawStuck ? " at limit" : "",
                pitch, pitchStuck ? " at limit" : "");
            return;
        }
        int dx = yawOk ? 0 : int(std::lround(deg * 16));
        int dy = pitchOk ? 0 : int(std::lround(-pitch * 12));
        dx = std::max(-600, std::min(600, dx));
        dy = std::max(-300, std::min(300, dy));
        if (i < 12 || i % 10 == 0) LOG("facing: step %d yaw err %.1f pitch err %.1f -> mouse %d,%d", i, deg, pitch, dx, dy);
        for (int k = 0; k < 4; ++k) {
            if (dx) MouseDx(dx / 4);
            if (dy) MouseDy(dy / 4);
            Sleep(10);
        }
        Sleep(60);
    }
    if (g_job == job) LOG("facing: gave up after 60 steps");
}

std::atomic<int> g_steer{0};
std::atomic<bool> g_steering{false};

// Movement keys W A S D (scancodes; movement is camera-relative).
void MoveKey(char vk, bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = WORD(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP);
    SendInput(1, &in, sizeof in);
}

// The keys held now: bit 0 W, 1 D, 2 S, 3 A.
void SetKeys(int& held, int want) {
    static const char kVk[] = {'W', 'D', 'S', 'A'};
    for (int k = 0; k < 4; ++k)
        if (((held >> k) & 1) != ((want >> k) & 1)) MoveKey(kVk[k], (want >> k) & 1);
    held = want;
}

constexpr float kPi = 3.14159265f;
float Wrap(float a) {
    while (a > kPi) a -= 2 * kPi;
    while (a < -kPi) a += 2 * kPi;
    return a;
}

// Straight-line walking with a simple obstacle detour (bug algorithm): head for the goal; when no progress for 1.5 s,
// walk 1.5 s along a heading turned away from it (right 60, left 60, right 100, left 100, ...), then head for the goal
// again. Used when the engine's go-to has no path (carrying something, leading someone, target off the navmesh).
// `via`: walked waypoints to pass first (trail::Route), each reached within 0.8 m; the next is taken once closer.
// Keys, not camera turns: W A S D (and diagonals) are chosen relative to the camera's direction, and that direction
// is learned from how the player actually moves (scripted scenes hold a fixed camera the mouse cannot turn: 02K's
// escape, 2026-11-28). It starts from the camera locator's direction when there is one.
void Steer(int job, std::vector<world::Vec3> via, world::Vec3 t) {
    g_steering = true;
    size_t wp = 0;
    float best = 1e9f;
    DWORD bestAt = GetTickCount(), start = GetTickCount(), detourUntil = 0;
    float detourRad = 0;
    int detours = 0;
    static const float kDetour[] = {60, -60, 100, -100, 140, -140, 45, -45};
    const char* result = "walk_stuck";
    // Camera yaw: world angle of the camera's forward, atan2(x, z); screen-right is (-fz, fx) (see AngleTo).
    float camYaw = 0;
    bool liveCamera = false;  // the camera locator follows the mouse: read it, do not learn
    {
        world::Pose c0, c1;
        if (world::CameraPose(c0)) {
            camYaw = std::atan2(c0.fx, c0.fz);
            MouseDx(240);  // ~10 degrees
            Sleep(120);
            if (world::CameraPose(c1)) {
                float turned = Wrap(std::atan2(c1.fx, c1.fz) - camYaw);
                liveCamera = std::fabs(turned) > 0.05f;
                camYaw = std::atan2(c1.fx, c1.fz);
            }
        }
        LOG("facing: steering with %s camera", liveCamera ? "the live" : "a learned (fixed)");
    }
    int held = 0, combo = -1;
    DWORD comboSince = 0;
    world::Vec3 sample{};
    DWORD sampleAt = 0;
    while (g_steer == job && GetTickCount() - start < 90000) {
        if (!input::GameInFront()) break;
        world::Pose me;
        if (!world::PlayerPose(me)) break;
        DWORD now = GetTickCount();
        auto d3 = [&](const world::Vec3& w) {
            float a = w.x - me.pos.x, b = (w.y - me.pos.y) * 2, c = w.z - me.pos.z;  // storeys count double
            return std::sqrt(a * a + b * b + c * c);
        };
        auto reached = [&](const world::Vec3& w) {
            return std::hypot(w.x - me.pos.x, w.z - me.pos.z) < 0.7f && std::fabs(w.y - me.pos.y) < 0.8f;
        };
        while (wp < via.size() && (reached(via[wp]) || (wp + 1 < via.size() && d3(via[wp + 1]) < d3(via[wp])))) {
            ++wp;
            best = 1e9f;
            bestAt = now;
        }
        bool onTrail = wp < via.size();
        world::Vec3 goal = onTrail ? via[wp] : t;
        float dx = goal.x - me.pos.x, dz = goal.z - me.pos.z, d = onTrail ? d3(goal) : std::sqrt(dx * dx + dz * dz);
        if (!onTrail && d <= 2.5f) {
            result = "walk_arrived";
            break;
        }
        if (d < best - 0.3f) {
            best = d;
            bestAt = now;
        }
        // Learn the camera direction from the motion of a key combination held for a while (fixed cameras only).
        world::Pose cam;
        if (liveCamera && world::CameraPose(cam)) {
            camYaw = std::atan2(cam.fx, cam.fz);
        } else if (combo >= 0 && now - comboSince > 350) {
            float mx = me.pos.x - sample.x, mz = me.pos.z - sample.z;
            if (mx * mx + mz * mz > 0.09f) {
                float moved = std::atan2(mx, mz);
                // combo k means "camera-relative angle k*45 degrees, clockwise (to the right)"; right of forward a is
                // a - 90 degrees in atan2(x, z) terms (right = (-fz, fx)).
                float observed = Wrap(moved + combo * kPi / 4);
                float diff = Wrap(observed - camYaw);
                camYaw = Wrap(camYaw + diff * (std::fabs(diff) > 1.0f ? 1.0f : 0.5f));
                sample = me.pos;
                sampleAt = now;
            }
        } else if (now - sampleAt > 1000 || combo < 0) {
            sample = me.pos;
            sampleAt = now;
        }
        float head = std::atan2(dx, dz);
        if (now < detourUntil) {
            head = Wrap(head + detourRad);
        } else if (now - bestAt > 1500) {  // blocked: go round
            if (detours >= int(sizeof kDetour / sizeof kDetour[0])) break;
            detourRad = -kDetour[detours++] * kPi / 180;  // positive = to the right
            detourUntil = now + 1500;
            bestAt = now + 1500;  // judge progress again after the detour
            LOG("facing: steer blocked at %.1f m; detour %.0f (camera yaw %.0f)", d, -detourRad * 180 / kPi,
                camYaw * 180 / kPi);
            continue;
        }
        // Camera-relative angle of the heading, clockwise: forward 0, right +90.
        float rel = Wrap(camYaw - head);
        int k = int(std::lround(rel / (kPi / 4)));
        k = (k % 8 + 8) % 8;
        static const int kKeys[8] = {1, 1 | 2, 2, 2 | 4, 4, 4 | 8, 8, 8 | 1};  // W, WD, D, SD, S, SA, A, AW
        if (k != combo) {
            combo = k;
            comboSince = now;
            sample = me.pos;
            sampleAt = now;
        }
        SetKeys(held, kKeys[k]);
        Sleep(60);
    }
    SetKeys(held, 0);
    g_steering = false;
    if (g_steer == job) {
        LOG("facing: steer ended (%s)", result);
        speech::SayEvent(text::Mod(result));
    }
}

// Holds the move keys toward `target` for `ms` (camera-relative, read from the live camera each step), then lets go.
// Silent: the walk that asked for it goes on afterwards.
void NudgeBody(int job, world::Vec3 target, DWORD ms) {
    g_steering = true;
    int held = 0;
    DWORD start = GetTickCount();
    float startY = 0;
    bool haveY = false;
    while (g_steer == job && GetTickCount() - start < ms && input::GameInFront()) {
        world::Pose me, cam;
        if (!world::PlayerPose(me) || !world::CameraPose(cam)) break;
        if (!haveY) startY = me.pos.y, haveY = true;
        // Dropping: the step left the floor (01C lift, 2026-12-01: Connor fell out of the world). Let go at once.
        if (me.pos.y < startY - 0.6f) {
            LOG("facing: nudge stopped, the character is dropping (%.2f -> %.2f)", startY, me.pos.y);
            break;
        }
        float dx = target.x - me.pos.x, dz = target.z - me.pos.z;
        if (dx * dx + dz * dz < 0.09f) break;
        float rel = Wrap(std::atan2(cam.fx, cam.fz) - std::atan2(dx, dz));
        int k = int(std::lround(rel / (kPi / 4)));
        k = (k % 8 + 8) % 8;
        static const int kKeys[8] = {1, 1 | 2, 2, 2 | 4, 4, 4 | 8, 8, 8 | 1};
        SetKeys(held, kKeys[k]);
        Sleep(50);
    }
    SetKeys(held, 0);
    g_steering = false;
    world::Pose me;
    if (world::PlayerPose(me))
        LOG("facing: nudge ended %.2f m from (%.2f, %.2f) after %lu ms", std::hypot(target.x - me.pos.x, target.z - me.pos.z),
            target.x, target.z, GetTickCount() - start);
}

}  // namespace

void Nudge(const world::Vec3& target, unsigned long ms) {
    int job = ++g_steer;
    std::thread(NudgeBody, job, target, DWORD(ms)).detach();
}

void SteerTo(const world::Vec3& target) { SteerVia({}, target); }

void SteerVia(const std::vector<world::Vec3>& via, const world::Vec3& target) {
    int job = ++g_steer;
    std::thread(Steer, job, via, target).detach();
}

void CancelSteer() {
    ++g_steer;
    for (char vk : {'W', 'D', 'S', 'A'}) MoveKey(vk, false);  // now, not at the loop's next turn
}

bool Steering() { return g_steering; }

bool Busy() { return g_busy > 0; }

void Face(const world::Vec3& target) {
    int job = ++g_job;
    std::thread(Run, job, target).detach();
}

}  // namespace dbha::facing
