#pragma once

// Scaleform menus: speaks the focused component (DBHA_focus) and, when a screen opens (DBHA_show from QDF_show),
// its non-interactive text (title, message). Rule 20: never every control; those are found by moving focus.
namespace dbha::screens {

void Init();  // registers the AS3 bridge handlers; call after as3::Install
bool MenuOpen();  // a MENU_* screen is shown (pause, options, main menu...); any thread

}  // namespace dbha::screens
