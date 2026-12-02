#pragma once

// Dialogue and action choices (MP_TEXTBLOCK_01): spoken together, sorted by their key, with the timer and the
// default choice; the picked one is announced.
namespace dbha::choices {

void Init();
bool AnyShown();     // any thread: a choice is on screen
bool TimedShown();   // any thread, never blocks: a choice with a countdown is on screen
bool SpeakCurrent();  // any thread; false when no choice is shown

}  // namespace dbha::choices
