#include "features/gesture.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <map>
#include <mutex>
#include <thread>

#include "core/log.h"
#include "core/difilter.h"
#include "features/facing.h"

namespace dbha::gesture {
namespace {

std::atomic<int> g_job{0};
std::atomic<int> g_holds{0};  // hold gestures running (a key or button is being held)

void Mouse(int dx, int dy, DWORD flags = MOUSEEVENTF_MOVE) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = flags;
    SendInput(1, &in, sizeof in);
}

void Scan(int sc, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = WORD(sc & 0xff);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0) | ((sc & 0x100) ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &in, sizeof in);
}

// Held inputs are shared between gestures that run at the same time (composite actions: "hold Q" and "hold mouse
// up" together, and the game re-shows the Q prompt in a new slot while it is held): a key or button goes down with
// its first holder and up with its last, so one gesture ending never releases another's hold (seen 2026-11-27:
// Markus carrying Carl, the second Q gesture's key-up dropped the first one's hold).
constexpr int kLmb = -1, kRmb = -2, kMmb = -3;
std::mutex g_heldMu;
std::map<int, int> g_held;  // scan code (or kLmb / kRmb) -> holders
void Send(int id, bool up) {
    if (id == kLmb) Mouse(0, 0, up ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN);
    else if (id == kRmb) Mouse(0, 0, up ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN);
    else if (id == kMmb) Mouse(0, 0, up ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_MIDDLEDOWN);
    else Scan(id, up);
}
void Press(int id) {
    std::lock_guard lk(g_heldMu);
    if (g_held[id]++ == 0) Send(id, false);
}
void Release(int id) {
    std::lock_guard lk(g_heldMu);
    int& n = g_held[id];
    if (n > 0 && --n == 0) Send(id, true);
}
bool HeldByOther(int id) {
    std::lock_guard lk(g_heldMu);
    auto it = g_held.find(id);
    return it != g_held.end() && it->second > 0;
}
// A tap / mash stroke: skipped while another gesture holds the same input (a key-up would end that hold).
void Tap(int id, int downMs) {
    if (HeldByOther(id)) {
        Sleep(downMs);
        return;
    }
    Send(id, false);
    Sleep(downMs);
    Send(id, true);
}

// A drag of `dist` mouse counts toward angle (0 = up, clockwise), spread over `ms`.
void Drag(double angle, int dist, int ms) {
    double r = angle * 3.14159265 / 180;
    double ux = std::sin(r), uy = -std::cos(r);  // screen y grows downward
    const int steps = 15;
    for (int i = 0; i < steps; ++i) {
        Mouse(int(std::lround(ux * dist / steps)), int(std::lround(uy * dist / steps)));
        Sleep(ms / steps);
    }
}

bool Done(const Spec& s) { return s.finished && s.finished(); }

WORD KeyFromLabel(const std::string& label) {
    if (label.size() == 1) {
        SHORT v = VkKeyScanA(label[0]);
        if (v != -1) return WORD(v & 0xff);
    }
    // TODO: multi-letter labels ("ESPACIO", "MAYÚS") once seen in game
    return 0;
}

// Mouse-motion actions count while the left button is held (verified 2026-11-25: LMB + drag up started and won a
// "take" prompt; a drag without a button only turns the camera; holding the right button opens the mind palace).
// Gyro actions hold both buttons (the game's PC tutorial text). GAME_CONFIG +0x7c0 "SetActionMouseHoldButtonType"
// reads 3 in game; its meaning in practice is not settled.
struct Buttons {
    bool both;
    explicit Buttons(bool bothButtons = false) : both(bothButtons) {
        Press(kLmb);
        if (both) Press(kRmb);
        Sleep(80);
    }
    ~Buttons() {
        Sleep(60);
        if (both) Release(kRmb);
        Release(kLmb);
    }
};

void Run(int job, Spec s) {
    struct HoldCount {
        bool on;
        explicit HoldCount(bool h) : on(h) { if (on) ++g_holds; }
        ~HoldCount() { if (on) --g_holds; }
    } holdCount(s.behavior == kHold);
    for (int i = 0; i < 40 && facing::Busy(); ++i) Sleep(50);  // let a camera turn finish first (max 2 s)
    Sleep(100);
    LOG("gesture: kind %d behavior %d angle %.0f rotation %.0f key '%s'", s.kind, s.behavior, s.angle, s.rotation,
        s.key.c_str());
    auto alive = [&] { return g_job == job; };
    switch (s.kind) {
        case kDrag: {
            Buttons held;
            if (s.behavior == kMash) {
                for (int i = 0; i < 40 && alive() && !Done(s); ++i) {
                    Drag(s.angle, 400, 60);
                    Drag(s.angle + 180, 400, 60);
                }
            } else if (s.behavior == kHold) {
                Drag(s.angle, 500, 150);
                for (int i = 0; i < 700 && alive() && !Done(s); ++i) Drag(s.angle, 40, 40);  // keep pushing (max ~30 s)
            } else {
                Drag(s.angle, 600, 250);
            }
            break;
        }
        case kRotate: {
            // The mouse moves a virtual stick: from the centre to the start angle, then along the circle by the sweep
            // (isStartCenterForRotation; start 270 + sweep 90 = left to top, for "open" prompts).
            Buttons held;
            const double R = 450;
            Drag(s.start, int(R), 150);
            double sweep = s.rotation == 0 ? 360 : s.rotation;
            double dir = sweep > 0 ? 1 : -1;
            int steps = int(std::fabs(sweep) / 5);
            double stepLen = R * 5 * 3.14159265 / 180;
            for (int i = 0; i < steps && alive(); ++i) {
                double pos = s.start + dir * (i * 5 + 2.5);  // stick angle along the arc
                double r = (pos + dir * 90) * 3.14159265 / 180;  // tangent direction
                Mouse(int(std::lround(std::sin(r) * stepLen)), int(std::lround(-std::cos(r) * stepLen)));
                Sleep(20);
            }
            Sleep(150);
            break;
        }
        case kWiggle: {
            Buttons held;
            for (int i = 0; i < 60 && alive() && !Done(s); ++i) {
                Drag(90, 300, 45);
                Drag(270, 300, 45);
            }
            break;
        }
        case kGyro: {
            Buttons held(true);
            int reps = s.behavior == kMash ? 30 : 1;
            for (int i = 0; i < reps && alive() && !Done(s); ++i) {
                Drag(s.angle, 700, 90);
                if (reps > 1) Drag(s.angle + 180, 700, 90);
            }
            break;
        }
        case kLook: {  // "Hokami" look-at prompts: bring the prompt's anchor to the screen centre and keep it there.
            // fPosX/fPosY: -1..1, x right, y up (mouse right = +x, mouse down = +y on screen: verified 2026-11-25);
            // (2, 2) = off screen.
            for (int i = 0; i < 160 && alive() && !Done(s); ++i) {
                float x, y;
                if (!s.screenPos || !s.screenPos(x, y)) break;
                if (i % 10 == 0) LOG("gesture: look %d pos %.2f,%.2f", i, x, y);
                if (x > 1.5f || y > 1.5f) {
                    // Off screen in a look-around view (02C shower and backyard door, 2026-12-02: a fixed "analyse"
                    // camera, the game's look icon with no anchor on screen; the clue's prompt is drawn only with the
                    // camera turned onto it): scan the camera and stop as soon as another prompt is drawn. The player
                    // acts on it. The icon's direction (always 330) is not where the clue is: the backyard door's was
                    // down-left, the shower statue's about 1000 counts down (the old rows reached 320 and missed it).
                    // Rows from eye level down, then up; each row sweeps from one side to the other (serpentine), so a
                    // view that stops turning at its edges keeps the rows aligned.
                    if (s.found) {
                        if (s.found()) break;
                        if (s.scanned) s.scanned(false);
                        bool hit = false;
                        int lastDx = 0, lastDy = 0;
                        auto seen = [&] {  // a prompt shows ~0.4 s after the camera reaches it
                            for (int w = 0; w < 9; ++w) {
                                if (s.found()) return true;
                                Sleep(50);
                            }
                            return s.found();
                        };
                        auto move = [&](int dx, int dy) {
                            Mouse(dx, dy);
                            lastDx = dx, lastDy = dy;
                            return (hit = seen());
                        };
                        const int kStep = 240, kHalf = 7;  // 120 counts turned about 5 degrees (2026-11-25)
                        auto sweep = [&](int dir, int steps) {
                            for (int k = 0; k < steps && alive() && !hit; ++k) move(dir * kStep, 0);
                        };
                        sweep(-1, kHalf);
                        sweep(1, 2 * kHalf);
                        int dir = -1, row = 0;
                        for (int dy : {400, 400, 400, -1600, -400}) {  // rows +400, +800, +1200, -400, -800
                            if (!alive() || hit) break;
                            row += dy;
                            if (!move(0, dy)) sweep(dir, 2 * kHalf);
                            dir = -dir;
                        }
                        if (hit) {
                            LOG("gesture: look scan found a prompt (row %d)", row);
                            Sleep(400);
                            if (!s.found()) Mouse(-lastDx, -lastDy);  // overshot: the prompt hid again
                        } else {
                            LOG("gesture: look scan found nothing");
                            if (s.scanned && alive()) s.scanned(true);
                        }
                        break;
                    }
                    Mouse(120, 0);  // no scan: sweep to the right (about 5 degrees a step) until it shows
                    Sleep(40);
                    continue;
                }
                if (std::hypot(x, y) > 0.04f) Mouse(int(std::lround(x * 120)), int(std::lround(-y * 120)));
                Sleep(50);
            }
            break;
        }
        case kKey: {
            if (s.key == "LMB" || s.key == "RMB" || s.key == "MMB") {
                int id = s.key == "LMB" ? kLmb : s.key == "RMB" ? kRmb : kMmb;
                if (s.behavior == kHold) {
                    Press(id);
                    for (DWORD t0 = GetTickCount(); GetTickCount() - t0 < DWORD(s.maxHoldMs) && alive() && !Done(s);)
                        Sleep(50);
                    Release(id);
                } else {
                    int n = s.behavior == kMash ? 190 : 1;
                    for (int i = 0; i < n && alive() && (i == 0 || !Done(s)); ++i) {
                        Tap(id, 60);
                        Sleep(40);
                    }
                }
                break;
            }
            int sc = s.scan;
            if (!sc) {
                WORD vk = KeyFromLabel(s.key);
                if (vk) sc = int(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
            }
            if (!sc) {
                LOG("gesture: no key for label '%s'", s.key.c_str());
                break;
            }
            // The game's binding may be one of the keys the mod hides from it (Tab to leave a magazine).
            struct Unblock {
                bool on;
                explicit Unblock(bool r) : on(r) { if (on) difilter::SetBlocking(false); }
                ~Unblock() { if (on) difilter::SetBlocking(true); }
            } unblock(difilter::IsReserved(sc));
            if (s.behavior == kMash) {
                for (int i = 0; i < 190 && alive() && !Done(s); ++i) {  // until the prompt ends, max 15 s
                    Tap(sc, 40);
                    Sleep(40);
                }
            } else if (s.behavior == kHold) {
                Press(sc);
                // until the prompt ends, max s.maxHoldMs
                for (DWORD t0 = GetTickCount(); GetTickCount() - t0 < DWORD(s.maxHoldMs) && alive() && !Done(s);)
                    Sleep(50);
                Release(sc);
            } else {
                Tap(sc, 80);
            }
            break;
        }
    }
    LOG("gesture: end");
}

}  // namespace

// Gestures run concurrently: the game combines prompts (keep holding Q while mashing E, verified 2026-11-25), so a
// new gesture must not cancel a running one. Each gesture ends by itself (bounded loops, or when its prompt ends).
bool HoldActive() { return g_holds > 0; }

void Perform(Spec s) {
    int job = g_job;  // shared job id: every gesture stays alive
    std::thread(Run, job, std::move(s)).detach();
}

}  // namespace dbha::gesture
