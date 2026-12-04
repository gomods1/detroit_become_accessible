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
// Called after every sequence event (StartMovie / StopMovie), on the thread that runs it: a point where the game
// itself plays sequences and sends script messages (assists sends its messages there; see assists.cpp).
void SetSafePoint(void (*fn)());
// Dev (RE): remember the objects of the next sequence clip whose name contains `part` ("seqwatch HankAgendaD"), and
// log their bytes ("seqdump <tag>": the clip object, its sequence instance and the handle, 0x600 bytes each).
void DevWatch(const std::string& part);
void DevDump(const std::string& tag);
std::vector<Event> TakeStarted();  // StartMovie events since the last call
// Bink videos opened since the last call (BinkOpen: TV channels and screens in the world, full-screen videos), as
// the file name without folders and extension ("" fields when the game passes a file handle instead of a name).
std::vector<std::string> TakeVideos();
// "Detroit_0401K_ON_THE_RUN_sMReceptionnistCyc" -> "0401K_sMReceptionnistCyc" (chapter title dropped).
std::string Short(const std::string& full);

}  // namespace dbha::sequences
