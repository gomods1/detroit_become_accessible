#pragma once
#include <string>
#include <vector>

// The engine's SCREEN_SELECTION_CONTROLLER (class 0xfe4): views where a reticle is moved over the screen and the
// engine fires OnSelectable(locator) when it comes within SelectionRadius of a registered SCRIPT_LOCATOR's screen
// projection (05M graffiti symbol search: "PULSA EL BOTÓN IZQUIERDO DEL RATÓN PARA ANALIZAR EL SÍMBOLO"). Its scan,
// FUN_140b44fc0(scanner), runs every frame while such a view is up; the hook copies what it computed.
// Layout: re/decomp/140b44fc0, 140b442a0 (static, 2026-11-28; see PATCH_TARGETS.md).
namespace dbha::selection {

struct Target {
    std::string name;   // locator dev name
    float x = 0, y = 0;  // screen position (same space as the reticle), valid when onScreen
    float dist = 0;      // engine's reticle distance (3.4e38 when off screen)
    bool onScreen = false;
};

struct Snapshot {
    unsigned long tick = 0;  // GetTickCount of the scan
    float rx = 0, ry = 0;    // reticle
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;  // screen rectangle the locators must lie in
    float radius = 0, delay = 0;
    int mode = 0;
    std::vector<Target> targets;
};

void Init();                  // installs the hook (before hooks::EnableAll)
bool Get(Snapshot& out);      // the latest scan, if one ran within the last 500 ms

}  // namespace dbha::selection
