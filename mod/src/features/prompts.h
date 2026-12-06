#pragma once

#include <string>
#include <utility>
#include <vector>

#include "game/gfx.h"
#include "game/world.h"

// Interaction and QTE prompts (Scaleform movie GLOBAL_ACTION_01, one instance per prompt): what to press, how
// (press, hold, mash, stick direction/rotation), what it does, and whether it succeeded.
namespace dbha::prompts {

void Init();  // registers AS3 bridge handlers; call after as3::Install
// Speaks the interaction prompts currently shown, nearest first: label, input, distance, side of the screen.
// Safe from any thread.
void ListVisible();
// Performs the most recently shown visible prompt with the mod's own mouse / key input (the "virtual keyboard":
// gestures a blind player cannot aim). Any thread.
void PerformCurrent();
// Arrow keys: performs the drawn mouse-direction prompt in the direction the player pressed (0 = up, clockwise);
// false when no such prompt is drawn.
bool PerformDirection(double angleDeg);
bool AnyVisible();  // any thread
bool TimedVisible();  // any thread, never blocks: a timed (QTE) prompt is drawn
// The drawn action prompts as (key "$GUI_ACTION_…", spoken text), look-at hints excluded (any thread).
std::vector<std::pair<std::string, std::string>> VisibleActions();
// The last spoken line of an action key's prompt ("AGARRAR, pulsa W"), "" if never read. Any thread.
std::string SpokenFor(const std::string& key);
unsigned long LastWinTick();  // GetTickCount of the last prompt won (a move made)
unsigned long LastStartTick();  // GetTickCount of the last prompt the player started (istart)
std::string LastStartTarget();  // the named point of that prompt ("Bedroom Magazines"), "" when it named none
// The scanner's "Actions" category: the visible prompts, nearest first. SelectStep(+1/-1) moves the choice and
// speaks it (delta 0: announce the category and choose the nearest); Enter performs the chosen one.
void SelectStep(int delta);
// The game's text for an action label ("GUI_ACTION_CLEAN" -> "LIMPIAR"), learned from the prompts drawn so far
// (kept in dbh_access/labels_<LANG>.txt); before that a readable form of the id ("clean"). Any thread.
std::string LabelFor(const std::string& key);
// The key the player bound to a pad button (1 Cross .. 8 R2), named for speech ("E", "botón derecho del ratón"), or
// "" (asked through the movie's QDF_GetVariable: call on the movie's thread with its `this`).
std::string PadButtonKeyName(const gfx::Value& self, int button);
// The player walked to this place (scanner, F8; key = the action label there if known, else empty): Enter then
// performs the prompt of the engine action at that place, and if none is drawn yet (off screen, another spot's
// prompt shown) walks closer to it.
void SetFocus(const std::string& key, const world::Vec3& pos, const std::string& name, bool place = true);
// Where to stand for the focused place's prompt, when that is not at the place itself (a graffiti high on a wall: its
// script zone on the street in front). Set after SetFocus, which clears it.
void SetApproach(const world::Vec3& pos);
// When the prompt Enter would take as "just announced" was said (0: none drawn now).
unsigned long AnnouncedAt();
unsigned long FocusTick();  // when the current Enter destination was set (0: none)
// Mod thread, every tick: drives the search around a focused place whose prompt is not drawn.
void Tick();
void CancelSearch();  // the player moved by hand
// A new objective arrived while a search walks around a place with no prompt drawn (a trigger zone: 01MB, 2026-12-01,
// the wheelchair reached the dining table, the breakfast scene played and the search walked on around the table).
// Ends the search and its walk; door detours go on. Any thread.
bool EndPlaceSearch(unsigned long objectiveAt);  // objectiveAt: GetTickCount when the objective arrived
bool Searching();
// A cinematic sequence started (scenes, every new clip): when it is named after the place being searched ("0201C_s
// HokamiKitchenDoorBlood" for "Corridor Kitchen Door Blood"), the search stops after its current spot instead of
// going round the place. Any thread.
void OnSequence(const std::string& sequence);
// A reading / close-up view is open (its "exit" prompt is drawn): performs the exit and returns true.
bool LeaveView();     // a focus search (or a door detour) is running

}  // namespace dbha::prompts
