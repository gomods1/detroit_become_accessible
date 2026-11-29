#pragma once

// Scaleform menus: speaks the focused component (DBHA_focus) and, when a screen opens (DBHA_show from QDF_show),
// its non-interactive text (title, message). Rule 20: never every control; those are found by moving focus.
namespace dbha::screens {

void Init();  // registers the AS3 bridge handlers; call after as3::Install
// The O key: the game's objectives view (objectives, threats, the countdown) opens only while the right mouse
// button is held; the mod holds it for 3 s and the HUD watcher reads the view (also into the Objectives buffer).
void ReviewObjectives();
bool MenuOpen();  // a MENU_* screen is shown (pause, options, main menu...); any thread

}  // namespace dbha::screens
