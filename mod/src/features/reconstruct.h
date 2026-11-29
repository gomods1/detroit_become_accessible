#pragma once

// Connor's crime-scene reconstruction (06CB Eden Club victim, 2026-11-29): after a scan, "RECONSTRUIR" (hold F) opens
// MP_TIMELINE_01: QDF_OnInitialize {startTime, endTime} (seconds), QDF_addHighlight {id, start, duration, state
// 'notfound'} (start / duration as fractions of the timeline), QDF_setProgress {fProgressValue 0..1} while the
// player scrubs time with D (forward) / A (back). Inside an event's span the game draws a hold-the-left-button prompt
// (unlabelled) that analyses it ("0 de 1 sucesos analizados"); Tab leaves.
// The mod: Enter scrubs to the next event not found yet (holds D or A until the timeline is inside its span or a
// prompt is drawn), then performs the prompt.
namespace dbha::reconstruct {

void Init();
bool Active();  // the reconstruction timeline is up
void Enter();
void Leave();  // Backspace: the game leaves with Tab, a key the mod keeps for itself (difilter)

}  // namespace dbha::reconstruct
