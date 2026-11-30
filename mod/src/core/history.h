#pragma once
#include <string>

// Review buffers (template 11): what the mod announced and the game's subtitles, browsed line by line with keys.
namespace dbha::history {

// kObjectives: every objective list and countdown the game showed (live readout: the O key, screens).
enum Buffer { kEvents = 0, kSubtitles = 1, kDescriptions = 2, kObjectives = 3, kCount = 4 };

void Add(Buffer b, const std::string& line);  // any thread
std::string Last(Buffer b);                    // newest line (empty: none); any thread
void Move(int delta);                          // previous / next line of the current buffer, spoken
void NextBuffer(int delta = 1);                // switch buffer (Ctrl+Right / Ctrl+Left), speaks name + newest line

}  // namespace dbha::history
