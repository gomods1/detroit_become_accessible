#include "features/control.h"

#include <windows.h>

#include <atomic>
#include <string>

#include "core/audio.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "features/autowalk.h"
#include "features/prompts.h"
#include "features/scenes.h"
#include "features/screens.h"
#include "game/world.h"

namespace dbha::control {
namespace {

constexpr DWORD kMinCinematicMs = 1000;  // a camera override shorter than this is a blip, not a scene
constexpr DWORD kSettleMs = 500;         // free (gameplay camera + player input) this long before the cue
constexpr DWORD kPollMs = 100;

DWORD g_cineStart = 0;    // first tick of the current cinematic episode (0: none)
DWORD g_cineLast = 0;     // last tick a cinematic camera was seen
bool g_fromLoad = false;  // the episode is a level load (no cinematic camera seen since)
DWORD g_freeSince = 0;    // gameplay camera with the player's input since
int g_lastLayers = -2, g_lastInput = -2;
DWORD g_heldSince = 0;  // a sequence camera and no player input since (0: not now)
bool g_useDone = false;  // this hold was matched with an interaction start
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
    if (g_loaded.exchange(false)) {  // a load counts as a cinematic: the first free moment after it is cued
        g_cineStart = now - kMinCinematicMs;
        g_cineLast = now;
        g_freeSince = 0;
        g_fromLoad = true;
    }
    int layers = world::CinematicCameraLayers();
    int input = world::GameplayCameraInput();
    if (layers != g_lastLayers || input != g_lastInput) {
        LOG("control: camera layers %d, player input %d", layers, input);
        g_lastLayers = layers;
        g_lastInput = input;
    }
    if (layers > 0) {  // a sequence camera has the view
        if (!g_cineStart) g_cineStart = now;
        g_cineLast = now;
        g_fromLoad = false;
    }
    // A scene ends a walk (2026-12-04, 02C): a walk to Hank started before or during the cordon scene went on after it
    // toward Hank's old spot in the street, back out through the cordon, where no path leads in again. The target was
    // taken before the scene moved everyone: after it, B aims at where the person is now. Only while the scene also
    // holds the player's input (a fixed camera the player walks under keeps input 1).
    if (layers > 0 && input != 1) {
        if (!g_heldSince) {
            g_heldSince = now;
            g_useDone = false;
        }
        // An interaction's close-up: the camera takes the view as the player starts the prompt (02C: istart and
        // camera within 70 ms, either first). USE: descriptions (features/scenes).
        if (!g_useDone && now - g_heldSince <= 500) {
            DWORD start = prompts::LastStartTick();
            if (start && static_cast<LONG>(now - start) < 2000 + static_cast<LONG>(now - g_heldSince)) {
                g_useDone = true;
                scenes::InteractionCamera(prompts::LastStartTarget());
            }
        }
        if (now - g_heldSince >= kMinCinematicMs && autowalk::Active()) {
            LOG("control: a scene holds the player during a walk; walk cancelled");
            autowalk::Cancel();
        }
    } else {
        g_heldSince = 0;
    }
    // The camera alone was not enough (2026-12-01): it comes back while scripts still hold the player (02K: Kara's
    // line, 7.5 s) and between two cinematics (02C bar intro, 3.5 s). Free = gameplay camera AND player input.
    if (layers != 0 || input != 1) {
        g_freeSince = 0;
        return;
    }
    if (!g_freeSince) g_freeSince = now;
    if (!g_cineStart || now - g_freeSince < kSettleMs) return;
    DWORD length = g_cineLast - g_cineStart;
    bool fromLoad = g_fromLoad;
    g_cineStart = 0;
    g_fromLoad = false;
    if (length < kMinCinematicMs) return;
    LOG("control: player free after %s", fromLoad ? "a load" : (std::to_string(length) + " ms of cinematic camera").c_str());
    audio::Play("control", 0, 1, 0);
    speech::Say(text::Mod("control_back"));
}

}  // namespace dbha::control
