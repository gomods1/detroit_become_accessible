#pragma once
#include <string>

// The game's subtitles (GLOBAL_SUBTITLES_01.QDF_createText {txtInput, character, id}): recorded in the subtitle
// history; spoken only when the player enables it (the voices are audible; useful for braille users).
namespace dbha::subtitles {

void Init();
void SetSpeak(bool on);
// The loc key of the last tutorial the game showed ("THOUGHTS_01C_TUTO_MINDPALACE_PC", no "$") and when.
std::string LastTutorial(unsigned long& at);
unsigned long LastLineAt();  // GetTickCount of the last subtitle line (0: none yet); any thread

}  // namespace dbha::subtitles
