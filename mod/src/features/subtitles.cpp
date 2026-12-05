#include "features/subtitles.h"

#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

#include <windows.h>

#include "core/history.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "game/as3bridge.h"
#include "game/gfx.h"
#include "features/prompts.h"

namespace dbha::subtitles {
namespace {

std::atomic<bool> g_speak{false};
std::atomic<unsigned long> g_lastLineAt{0};

// Tutorials that say "use the following keys" draw the keys as images (GLOBAL_TUTORIAL_01 iPadButton): name them
// after the tutorial text has been read. 12 = movement keys (KeyboardDisplay.as: Forward/Backward/Left/Right).
std::mutex g_tutoMu;
std::string g_tutoKey;
DWORD g_tutoAt = 0;

void OnTutorial(const gfx::Value& self, const gfx::Value& d) {
    {
        std::string k = gfx::GetString(d, "sText");
        if (!k.empty() && k[0] == '$') k.erase(0, 1);
        std::lock_guard lk(g_tutoMu);
        g_tutoKey = k;
        g_tutoAt = GetTickCount();
    }
    static int last = -1;
    static DWORD lastAt = 0;
    int b = int(gfx::GetNumber(d, "iPadButton", 0));
    std::string key = gfx::GetString(d, "sText");
    if (b == last && GetTickCount() - lastAt < 3000) return;
    last = b;
    lastAt = GetTickCount();
    LOG("tutorial %s iPadButton %d", key.c_str(), b);
    // Pad buttons 1..8 (Cross .. R2) are drawn with the key the player bound to them (THOUGHTS_0101M_TUTO_CAMSWITCH_PC:
    // iPadButton 7 = R1, the camera switch: on keyboard drawn with iKeybinding_Switch_Cam, see PadButtonKeyName).
    // On keyboard the tutorial draws a mouse for 3 / 19 (left button), 8 (right button) and 11 (mouse move)
    // (GLOBAL_TUTORIAL_01.QDF_setText -> MouseDisplay); the tutorial text names them, the key binding would not.
    if (b == 3 || b == 8 || b == 11 || b == 19) return;
    // The mod says this tutorial its own way (screens: "tuto_<key>"): the game's key is not the one to press (06CB
    // memory video: "Tecla: A." after "Pulsa Intro para avanzar la memoria", 2026-11-29).
    {
        std::string k = key;
        if (!k.empty() && k[0] == '$') k.erase(0, 1);
        if (text::Has("tuto_" + k)) return;
    }
    std::string line;
    if (b == 12) line = text::Mod("tuto_keys_move");
    else if (b >= 1 && b <= 8) {
        std::string name = prompts::PadButtonKeyName(self, b);
        if (!name.empty()) line = text::Format("tuto_key", name);
    }
    if (line.empty()) return;
    std::thread([line] {
        Sleep(1800);  // after the tutorial text itself
        speech::SayEvent(line);
    }).detach();
}

void OnTrace(void*, const gfx::Value* a, unsigned n) {
    if (n < 3 || !gfx::IsObject(a[2])) return;
    if (gfx::ToString(a[1]) == "GLOBAL_TUTORIAL_01.QDF_setText") {
        OnTutorial(a[0], a[2]);
        return;
    }
    if (gfx::ToString(a[1]) != "GLOBAL_SUBTITLES_01.QDF_createText") return;
    std::string line = text::Clean(gfx::GetString(a[2], "txtInput"));
    if (line.empty()) return;
    // The game creates some exchanges twice within a few seconds (02M phone call; 03K laundromat: "A", "B", "A",
    // "B"): a line already shown in the last 5 s is not repeated.
    static std::deque<std::pair<DWORD, std::string>> recent;
    DWORD now = GetTickCount();
    while (!recent.empty() && now - recent.front().first > 5000) recent.pop_front();
    for (auto& r : recent)
        if (r.second == line) return;
    recent.emplace_back(now, line);
    g_lastLineAt = now;
    LOG("subtitle: %s", line.c_str());  // every line (the trace log is capped); tools/playtest/capture.py follows it
    history::Add(history::kSubtitles, line);
    if (g_speak) speech::Say(line);
}

}  // namespace

void Init() { as3::On("DBHA_trace", OnTrace); }
void SetSpeak(bool on) { g_speak = on; }
unsigned long LastLineAt() { return g_lastLineAt; }

std::string LastTutorial(unsigned long& at) {
    std::lock_guard lk(g_tutoMu);
    at = g_tutoAt;
    return g_tutoKey;
}

}  // namespace dbha::subtitles
