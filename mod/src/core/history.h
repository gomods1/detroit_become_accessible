#pragma once
#include <string>

// Review buffers (template 11): what the mod announced and the game's subtitles, browsed line by line with keys.
namespace dbha::history {

enum Buffer { kEvents = 0, kSubtitles = 1, kDescriptions = 2, kCount = 3 };

void Add(Buffer b, const std::string& line);  // any thread
void Move(int delta);                          // previous / next line of the current buffer, spoken
void NextBuffer(int delta = 1);                // switch buffer (Ctrl+Right / Ctrl+Left), speaks name + newest line

}  // namespace dbha::history
