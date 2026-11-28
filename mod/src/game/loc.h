#pragma once
#include <string>

// The game's own localized strings, in the player's language, read at runtime through any QD movie's public
// QD_UI_DATA.QDF_Translate(key) (native implementation): action labels, chapter titles, menu texts… Nothing of the
// game's text ships with the mod. Calls must run on the UI thread inside an AS3 callback, so lookups are
// asynchronous: Translate() returns the cached text, or "" and queues the key; the next AS3 trace call resolves it.
namespace dbha::loc {

void Init();
// Loc key without '$' ("GUI_ACTION_VENTILATE"). "" while not resolved yet or unknown to the game.
std::string Translate(const std::string& key);
// Queue keys now so later Translate() calls hit the cache.
void Prefetch(const std::string& key);

}  // namespace dbha::loc
