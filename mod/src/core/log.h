#pragma once
#include <string>

// Mod log (dbh_access\DetroitAccess.log; the three previous launches' logs are kept as DetroitAccess.1.log ..
// .3.log) and event log (DetroitAccess_events.txt).
namespace dbha::log {

void Init(const std::wstring& dir);
void Write(const char* fmt, ...);
void Event(const std::string& utf8);  // one line in the event log file (bug reports from blind players)
std::string Utf8(const std::wstring& w);
std::wstring Wide(const std::string& s);
const std::wstring& Dir();  // mod folder with trailing backslash

}  // namespace dbha::log

#define LOG(...) ::dbha::log::Write(__VA_ARGS__)
