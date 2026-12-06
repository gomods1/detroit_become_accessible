#pragma once
#include <cstdint>
#include <string>

// Scene descriptions (audio description of cutscenes, scenes, rooms): authored text the mod speaks when the game
// reaches a known point. Points are recognised from text the game shows, in any language:
//   - every subtitle segment and every game text the mod announces (objectives, scene cards, HUD) is normalised and
//     hashed (Hash); dbh_access\scenes\anchors.txt maps hashes of the game's texts in all 25 languages to their
//     loc key (generated offline by tools/scenes.py from the loc tables: no game text ships);
//   - the chapter comes from the flowchart states the game sends while loading ("01KB_cleanBathroom" -> 01KB).
// Descriptions: dbh_access\scenes\<LANG>.txt (fallback ENG.txt), lines "KEY=text"; KEY is a loc key
// ("X0301K_…", "THOUGHTS_…") or "@<chapter>" (spoken after the chapter loads). Each fires once per load.
namespace dbha::scenes {

void Init();
// Game text observed (any thread): subtitle segments, announced HUD lines…
void Observe(const std::string& text);
// Hash of a text after normalisation; must match tools/scenes.py norm_hash().
uint64_t Hash(const std::string& utf8);
// The chapter code of the loaded level ("01KB"), empty before the first load.
std::string Chapter();
// A flowchart checkpoint got the focus in the chapter menu ("06MA_start"): a level loaded from it starts there.
void NoteCheckpoint(const std::string& var);
// A description by key (current language, ENG fallback), "" when none. Does not fire it.
std::string Text(const std::string& key);
// Speak description `key` (once per load, like every anchor) and keep it in the Descriptions buffer; false when it
// has no description or was already spoken since the load.
bool Describe(const std::string& key);
// The cinematic camera took over right after the player started an interaction (features/control): fires the
// "USE:<sequence>[/<clip>]" descriptions of the clips playing now. Mod thread.
void InteractionCamera(const std::string& point);  // point: the started prompt's named point, "" none
// First sentence of a description ("Red room. Pink neon ..." -> "Red room").
std::string Title(const std::string& description);

}  // namespace dbha::scenes
