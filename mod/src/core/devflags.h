#pragma once

// Development switches for bisecting (crash hunts): dbh_access\dev_flags.txt, one flag name per line, read once at
// startup. Players never need it; absent file = every flag off.
//   no_abc     load the game's AS3 unpatched (no injected ExternalInterface calls)
//   speech_log_only  speech is only written to the log (no Prism backend: no voice, no TTS cost)
namespace dbha::devflags {

void Load();                    // after log::Init
bool On(const char* name);

}  // namespace dbha::devflags
