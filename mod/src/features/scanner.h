#pragma once
#include <string>

// Nearby characters and objects from the engine's entity tables (game/world), nearest first, with distance and
// direction relative to the player character's facing (rule 21: where the thing is, never where to go).
namespace dbha::scanner {

void Init();
void NextCategory(int delta);  // PageDown / PageUp: actions (visible prompts) / places / people / objects
void Select(int delta);    // Tab / Shift+Tab: next / previous item (rescans first if there is none)
// Autowalk to the selected item. A person is followed: walked after again whenever they move on (05K: Zlatko leads
// Kara through the house, waiting a few metres ahead), until a prompt or choice shows, the player stops the walk,
// or the person stays put for 30 s.
void WalkToSelected();
void StopFollow();  // B / W A S D stopped the walk
void FaceSelected();       // turn the camera toward the selected item
// Development (dbh_access\dev_cmd.txt): select the first item of any category whose name contains `part`
// (case-insensitive) as if the player had cycled to it; log every item of every category.
bool SelectMatching(const std::string& part);
void DumpAll();
std::string SelectedName();  // the selected item's name in a Places/People/Objects view, else ""
bool InActionsView();  // the Actions view (visible prompts) is the current one
// The player chose a place / person / object (Tab, PageUp/Down, the objective helper) after `tick` (GetTickCount):
// Enter then acts on that item (walks there and performs or searches its action), not on an older walk target.
bool ChosenSince(unsigned long tick);
unsigned long ChosenTick();  // GetTickCount of the last choice (0: none)
void FocusSelected();  // make the chosen item Enter's destination (prompts::SetFocus), without walking
// A new objective appeared (its key, e.g. THOUGHTS_0201K_TAKEBUS; any thread). On the next Tick the scanner looks
// for a nearby thing whose name the key mentions ("Bus"), selects it and says so: B then walks there at once (timed
// scenes leave seconds, 02K's bus: about 12 s).
void QueueObjective(const std::string& key);
// Suggests again the place for the latest objective that has one (hints.txt): the O key when the game shows no
// objective list (06CB, 2026-11-30: after Hank's talk the witnesses to check were enabled, O read only the countdown).
void RepeatObjective();
bool HasHint(const std::string& key);  // hints.txt names a place for this objective key
void Tick();  // mod thread

}  // namespace dbha::scanner
