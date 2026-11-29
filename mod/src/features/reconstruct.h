#pragma once

// Connor's crime-scene reconstruction (06CB Eden Club victim, 2026-11-29): after a scan, "RECONSTRUIR" (hold F) opens
// MP_TIMELINE_01: QDF_OnInitialize {startTime, endTime} (seconds), QDF_addHighlight {id, start, duration, state
// 'notfound'} (start / duration as fractions of the timeline), QDF_setProgress {fProgressValue 0..1} while the
// player scrubs time with D (forward) / A (back). Inside an event's span the game draws a hold-the-left-button prompt
// (unlabelled) that analyses it ("0 de 1 sucesos analizados"); Tab leaves.
// The mod: Enter scrubs to the next event not found yet (holds D or A until the timeline is inside its span or a
// prompt is drawn), then performs the prompt.
//
// Memory video tracking (06CB, 2026-11-29: probing a Traci's memory, "LOCALIZA AL SOSPECHOSO"): MP_TIMELINE_TRACKING,
// QDF_OnInitialize {hideExit, startTime, endTime} then {iStartHour..iEndSec}, QDF_addChunk {iChunkId, fStart, fEnd,
// iState} (one chunk per android's memory; the current one has iState 2), QDF_setProgress {fProgressValue} while D / A
// scrub. At one moment a hold-the-left-button prompt is drawn over the android who saw the suspect; holding it calls
// QDF_dataFound ("HAS ENCONTRADO LA POSICIÓN DEL SOSPECHOSO", a line saying where the suspect went) and the timeline
// stops moving; Tab leaves. Same keys: Enter scrubs forward until the prompt is drawn and performs it.
namespace dbha::reconstruct {

void Init();
bool Active();  // a reconstruction or memory tracking timeline is up
void Enter();
void Leave();  // Backspace: the game leaves with Tab, a key the mod keeps for itself (difilter)

}  // namespace dbha::reconstruct
