#pragma once
#include <windows.h>

namespace dbha::crash {

void Install();
// After hooks::Init: keeps the mod's filter installed when the game sets its own (chained).
void KeepFilter();
// Logs another thread's instruction pointer and the code addresses found on its stack (module+offset), and writes
// dbh_access/DetroitAccess_hang.dmp. For hangs: the thread is suspended only while its registers and stack are
// copied (no locks taken meanwhile).
// Called (on the crashing thread, before the dump) when the AS3 collector faults: log the mod's recent activity.
void OnGcCrash(void (*fn)());
// Logs the calling thread's return addresses (module+offset) under the heading `what`.
void LogBacktrace(const char* what);
void ReportStuckThread(DWORD tid, const char* why);

}  // namespace dbha::crash
