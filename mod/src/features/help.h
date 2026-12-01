#pragma once

// F1 help (START_HERE section 15): a browsable list for the current play mode or screen. Contexts, highest priority
// first: route preview (preconstruct), reconstruction / memory video, analysis views, choices, game menus,
// exploration. Each context's text is one mod string "help_<context>" whose entries are separated by '|'.
// While the list is open the mod owns Up / Down / Home / End / Enter / Escape (hidden from the game, difilter
// modal claim): arrows read the entries, F1 / Escape / Enter close it.
namespace dbha::help {

bool IsOpen();
void Open();
void Close();
// Mod thread, every tick while the game is in front. True when the help list took the keys this tick.
bool HandleKeys();

}  // namespace dbha::help
