#include "features/help.h"

#include <windows.h>

#include <string>
#include <vector>

#include "core/difilter.h"
#include "core/input.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "features/analysis.h"
#include "features/choices.h"
#include "features/preconstruct.h"
#include "features/reconstruct.h"
#include "features/screens.h"

namespace dbha::help {
namespace {

bool g_open = false;
std::vector<std::string> g_entries;
int g_index = 0;
// Closed, but the key that closed it (Escape, Enter) may still be down: the claim stays until every modal key is up.
// Dropping it on the key-down let the same Escape reach the game (main menu quit popup, 2026-12-01).
bool g_releasing = false;

bool ModalKeyDown() {
    for (int vk : {VK_ESCAPE, VK_RETURN, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_HOME, VK_END})
        if (input::Down(vk)) return true;
    return false;
}

// The active context, modes before screens (START_HERE 15).
const char* Context() {
    if (preconstruct::Active()) return "preconstruct";
    if (reconstruct::Active()) return "reconstruct";
    if (analysis::Active() || analysis::MarkerMode() || analysis::SelectionView()) return "analysis";
    if (choices::AnyShown()) return "choice";
    if (screens::MenuOpen()) return "menu";
    return "explore";
}

std::vector<std::string> Split(const std::string& s) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= s.size()) {
        size_t bar = s.find('|', start);
        std::string part = s.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
        size_t a = part.find_first_not_of(' '), b = part.find_last_not_of(' ');
        if (a != std::string::npos) out.push_back(part.substr(a, b - a + 1));
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    return out;
}

void SayEntry() { speech::Say(g_entries[g_index]); }

}  // namespace

bool IsOpen() { return g_open; }

void Open() {
    const char* ctx = Context();
    g_entries = Split(text::Mod(("help_" + std::string(ctx)).c_str()));
    if (g_entries.empty()) return;
    g_open = true;
    g_index = 0;
    difilter::SetModal(true);
    LOG("help: open '%s' (%zu entries)", ctx, g_entries.size());
    speech::Say(text::Format("help_open", text::Mod(("help_ctx_" + std::string(ctx)).c_str())) + " " + g_entries[0]);
}

void Close() {
    if (!g_open) return;
    g_open = false;
    g_releasing = true;
    LOG("help: closed");
    speech::Say(text::Mod("help_closed"));
}

bool HandleKeys() {
    if (g_releasing) {
        if (ModalKeyDown()) return true;
        g_releasing = false;
        difilter::SetModal(false);
    }
    if (!g_open) {
        if (input::PressedEdge(VK_F1) && !input::Ctrl() && !input::Alt()) {
            Open();
            return true;
        }
        return false;
    }
    const int n = static_cast<int>(g_entries.size());
    if (input::PressedEdge(VK_F1) || input::PressedEdge(VK_ESCAPE) || input::PressedEdge(VK_RETURN)) {
        Close();
    } else if (input::Pressed(VK_DOWN)) {
        if (g_index + 1 < n) ++g_index;
        SayEntry();  // at the last entry it is said again (no wrap): never silence for an arrow
    } else if (input::Pressed(VK_UP)) {
        if (g_index > 0) --g_index;
        SayEntry();
    } else if (input::PressedEdge(VK_HOME)) {
        g_index = 0;
        SayEntry();
    } else if (input::PressedEdge(VK_END)) {
        g_index = n - 1;
        SayEntry();
    }
    return true;  // open: no other mod key acts
}

}  // namespace dbha::help
