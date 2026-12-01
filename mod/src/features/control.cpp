#include "features/control.h"

#include <windows.h>

#include <atomic>
#include <string>

#include "core/audio.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "features/screens.h"
#include "game/world.h"

namespace dbha::control {
namespace {

constexpr DWORD kMinCinematicMs = 1000;  // a camera override shorter than this is a blip, not a scene
constexpr DWORD kSettleMs = 1000;        // the gameplay camera must hold this long (a cut between two shots
                                         // can pass through the gameplay camera)
constexpr DWORD kLoadSettleMs = 10000;   // after a load: 06CB opens with ~6.5 s of date card in the gameplay
                                         // camera before its intro cinematic takes the view (2026-12-01)
constexpr DWORD kPollMs = 100;

DWORD g_cineStart = 0;  // first tick of the current cinematic episode (0: none)
DWORD g_cineLast = 0;   // last tick a cinematic camera was seen
bool g_fromLoad = false;  // the episode is a level load (no cinematic camera seen since)
DWORD g_freeSince = 0;  // gameplay camera since
int g_lastLayers = -2;
std::atomic<bool> g_loaded{false};

}  // namespace

void LevelLoaded() { g_loaded = true; }

void Tick() {
    static DWORD lastPoll = 0;
    DWORD now = GetTickCount();
    if (now - lastPoll < kPollMs) return;
    lastPoll = now;
    if (screens::MenuOpen()) {  // paused or in menus: the game is frozen, the episode waits
        g_freeSince = 0;
        return;
    }
    if (g_loaded.exchange(false)) {  // a load counts as a cinematic: the first gameplay camera after it is cued
        g_cineStart = now - kMinCinematicMs;
        g_cineLast = now;
        g_freeSince = 0;
        g_fromLoad = true;
    }
    int layers = world::CinematicCameraLayers();
    if (layers != g_lastLayers) {
        LOG("control: camera layers %d -> %d", g_lastLayers, layers);
        g_lastLayers = layers;
    }
    if (layers < 0) {  // no director (main menu start-up, loading): no evidence either way
        g_freeSince = 0;
        return;
    }
    if (layers > 0) {  // a sequence camera has the view
        if (!g_cineStart) g_cineStart = now;
        g_cineLast = now;
        g_freeSince = 0;
        g_fromLoad = false;
        return;
    }
    if (!g_freeSince) g_freeSince = now;
    if (!g_cineStart || now - g_freeSince < (g_fromLoad ? kLoadSettleMs : kSettleMs)) return;
    DWORD length = g_cineLast - g_cineStart;
    bool fromLoad = g_fromLoad;
    g_cineStart = 0;
    g_fromLoad = false;
    if (length < kMinCinematicMs) return;
    LOG("control: gameplay camera back after %s",
        fromLoad ? "a load" : (std::to_string(length) + " ms of cinematic camera").c_str());
    audio::Play("control", 0, 1, 0);
    speech::Say(text::Mod("control_back"));
}

}  // namespace dbha::control
