#pragma once
#include <string>
#include <vector>

// Cinematic sequences as the engine plays them: every cutscene, scripted scene and ambient loop is a named sequence
// ("Detroit_0401K_ON_THE_RUN_sMReceptionnistCyc") whose clips ("movies": "Movie", "CYC", "TRANSITION01") start and
// stop. FUN_140715ce0(twitch, movieHandle*, const char* event) formats these events for the Twitch integration and is
// called on every StartMovie / StopMovie whether Twitch is on or not (the gate is inside). Descriptions anchor on
// these names, so wordless cinematics are covered too (subtitles are not needed: the player hears the voices).
namespace dbha::sequences {

struct Event {
    std::string sequence;  // short form "0401K_sMReceptionnistCyc" (see Short())
    std::string movie;     // "Movie", "CYC"…
    unsigned long tick;
};

void Init();  // installs the hooks (before hooks::EnableAll)
// Timer-stage hold (re/NAV_RE.md 9d): each time a clip of one of `sequences` (short names, "0201C_sHouseHankAgendaD")
// starts, the mod withholds `seconds` of play from it: its movie update gets dt 0, the way the game itself holds it
// (movie flags +0x294 bit 4) while Connor is in a close-up; time the game holds it itself does not count. Then it
// plays on normally. seconds 0 = off (also releases a clip being held). Any thread.
void SetHold(std::vector<std::string> sequences, double seconds);
bool TakeHoldOver();  // a held clip's withheld time ran out since the last call
// Dev (RE): remember the objects of the next sequence clip whose name contains `part` ("seqwatch HankAgendaD"): log
// its live movie's update once a second and on every flag change ("moviewatch"), and dump the bytes on "seqdump
// <tag>" (the clip resource, its sequence instance, the handle and the live movie, 0x600 bytes each).
void DevWatch(const std::string& part);
void DevDump(const std::string& tag);
std::vector<Event> TakeStarted();  // StartMovie events since the last call
// Clips started and not stopped yet, "sequence/clip" (short names). A level load may destroy movies without a
// StopMovie: features/scenes calls ClearPlaying when a level loads.
std::vector<std::string> Playing();
void ClearPlaying();
// Bink videos opened since the last call (BinkOpen: TV channels and screens in the world, full-screen videos), as
// the file name without folders and extension ("" fields when the game passes a file handle instead of a name).
std::vector<std::string> TakeVideos();
// "Detroit_0401K_ON_THE_RUN_sMReceptionnistCyc" -> "0401K_sMReceptionnistCyc" (chapter title dropped).
std::string Short(const std::string& full);

}  // namespace dbha::sequences
