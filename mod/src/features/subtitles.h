#pragma once

// The game's subtitles (GLOBAL_SUBTITLES_01.QDF_createText {txtInput, character, id}): recorded in the subtitle
// history; spoken only when the player enables it (the voices are audible; useful for braille users).
namespace dbha::subtitles {

void Init();
void SetSpeak(bool on);

}  // namespace dbha::subtitles
