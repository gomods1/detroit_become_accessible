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
std::vector<Event> TakeStarted();  // StartMovie events since the last call
// Bink videos opened since the last call (BinkOpen: TV channels and screens in the world, full-screen videos), as
// the file name without folders and extension ("" fields when the game passes a file handle instead of a name).
std::vector<std::string> TakeVideos();
// "Detroit_0401K_ON_THE_RUN_sMReceptionnistCyc" -> "0401K_sMReceptionnistCyc" (chapter title dropped).
std::string Short(const std::string& full);

}  // namespace dbha::sequences
