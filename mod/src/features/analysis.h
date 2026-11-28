#pragma once
#include <functional>
#include <string>
#include <string>

// Crime-scene analysis assist (MP_ANALYSE_RETICLE): announces the clues, and aims at / analyses the next one.
namespace dbha::analysis {

void Init();
void Tick();         // mod thread: announces screen-selection views (05M symbol search)
bool Active();       // the analysis reticle is on screen
void AnalyzeNext();  // any thread
// Connor's face scan: hold the right button (the scan view lasts only while held), aim at the target nearest the
// reticle and hold the left button to analyse it.
void ScanAndAnalyze();
// Kara's quick-thinking view (02K): markers whose choice shows only under the reticle. NextMarker sweeps the view
// once to find every choice, then moves the reticle to the next / previous one (it is announced; Enter picks it).
bool MarkerMode();
// A screen-selection view is up (an analysis reticle with registered locators): a hold that opened it is kept.
bool SelectionView();
// Backspace in a selection view: the hold that keeps it open lets go (the view closes).
void RequestLeave();
bool LeaveRequested(unsigned long since);  // a leave was requested after `since` (GetTickCount)
// Every thought key shown (scenes): a hidden-symbol sweep stops when one appears.
void NoteThought(const std::string& key);
bool InMarkerView();  // Kara's quick-thinking view is up (prompts drawn now are planned moves)
void NextMarker(int delta);
// Brings a selection-view locator onto the reticle without acting on it (any thread); `done` gets 1 centred,
// 0 view closed / replaced, -1 unreachable. A later call or CancelAim replaces it.
void AimLocator(const std::string& name, std::function<void(int)> done);
void CancelAim();

}  // namespace dbha::analysis
