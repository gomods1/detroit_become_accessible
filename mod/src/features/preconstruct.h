#pragma once
#include <string>
#include <vector>

// Markus' preconstruction (05M roof gap, 2026-11-28): time stops, MP_TIMELINE_PRECONSTRUCT shows a timeline of
// "chunks" (QDF_addChunk {chunkId, start, end, successful, childId, lastChunk}) and the engine's selection view
// registers one locator per possible route of the current section ("slPrec2_N01_Fail" / "_Succ", then N02_*). A
// sighted player aims the reticle at a route (QDF_highlightChunk), holds the preview key (D) to watch Markus try it,
// rewinds with A after a route that fails (a thought says why: THOUGHTS_0501M_PRECFAIL*), and once the last section
// succeeds the game offers CALCULAR and EJECUTAR prompts.
// The mod: Tab / Shift+Tab choose a route of the current section (said with its direction, distance and height from
// Markus, never whether it works) and aim at it; Enter previews it (holds the preview key until the preview stops);
// Backspace rewinds (holds the rewind key). The timeline's timer text is not spoken.
namespace dbha::preconstruct {

void Init();
void Tick();                // mod thread: announces each section and its routes
bool Active();              // the preconstruction timeline is up
bool HasRoutes();           // ... and the current section has routes to choose from
void Next(int delta);       // Tab / Shift+Tab
void Enter();               // preview the chosen route (or choose the first)
void Rewind();              // Backspace
void NoteThought(const std::string& key);                 // scenes: every thought key shown
void NoteTimelineTexts(const std::vector<std::string>& t);  // screens: the timeline's texts (key labels, timer)

}  // namespace dbha::preconstruct
