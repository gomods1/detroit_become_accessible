#pragma once
#include <string>

// Audio cue engine (template rule 21): the mod's own output stream, procedurally synthesised cues.
// Positions are listener-relative metres: x = right, y = forward, z = up.
// Mapping (CUES.md): pan = azimuth, low-pass "muffled" = behind, pitch = height, repetition rate = closeness
// (caller chooses the interval), timbre = category, gain falls with distance.
namespace dbha::audio {

void Init();
void Shutdown();
bool Ready();

void Play(const std::string& cue, float x, float y, float z, float gain = 1.f);
// Repeating voice keyed by id; call every tick to keep it alive (stops ~600 ms after the last update).
void Voice(const std::string& id, const std::string& cue, float x, float y, float z, float intervalMs, float gain = 1.f);
void StopVoice(const std::string& id);
void StopAll();
void SetMaster(float v);
void SetFamily(const std::string& family, float v);
void SetSilenced(bool on);
bool Silenced();
bool HasCue(const std::string& cue);
std::string CueList();  // comma-separated names (audio glossary)

}  // namespace dbha::audio
