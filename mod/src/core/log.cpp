#include "core/log.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <share.h>

namespace dbha::log {

static FILE* g_file = nullptr;
static FILE* g_events = nullptr;
// A CRITICAL_SECTION, not std::mutex: re-entry on the same thread (a crash handler logging while a log call is in
// progress) must not throw, and lines are formatted before the lock is taken, so a bad %s pointer faulting inside
// formatting (caught by a caller's __try) can never leave the lock held (that deadlocked or aborted the game).
static CRITICAL_SECTION g_cs;
static bool g_csReady = [] {
    InitializeCriticalSection(&g_cs);
    return true;
}();
struct Lock {
    Lock() { EnterCriticalSection(&g_cs); }
    ~Lock() { LeaveCriticalSection(&g_cs); }
};
static LARGE_INTEGER g_start, g_freq;
static std::wstring g_dir;

// The previous launches' logs are kept as DetroitAccess.1.log (last) .. .3.log: a crash log must survive the
// relaunch that follows it.
static void Rotate(const std::wstring& dir) {
    auto name = [&](int i) { return dir + (i ? L"DetroitAccess." + std::to_wstring(i) + L".log" : L"DetroitAccess.log"); };
    DeleteFileW(name(3).c_str());
    for (int i = 2; i >= 0; --i) MoveFileW(name(i).c_str(), name(i + 1).c_str());
}

void Init(const std::wstring& dir) {
    g_dir = dir;
    CreateDirectoryW(dir.c_str(), nullptr);
    Rotate(dir);
    g_file = _wfsopen((dir + L"DetroitAccess.log").c_str(), L"w", _SH_DENYNO);
    g_events = _wfsopen((dir + L"DetroitAccess_events.txt").c_str(), L"w", _SH_DENYNO);
    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_start);
}

const std::wstring& Dir() { return g_dir; }

void Write(const char* fmt, ...) {
    if (!g_file) return;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    double t = double(now.QuadPart - g_start.QuadPart) / double(g_freq.QuadPart);
    char line[2048];
    int n = snprintf(line, sizeof line, "[%9.3f] ", t);
    va_list args;
    va_start(args, fmt);
    vsnprintf(line + n, sizeof line - n - 1, fmt, args);
    va_end(args);
    Lock lock;
    fputs(line, g_file);
    fputc('\n', g_file);
    fflush(g_file);
}

void Event(const std::string& s) {
    if (!g_events) return;
    Lock lock;
    fprintf(g_events, "%s\n", s.c_str());
    fflush(g_events);
}

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

}  // namespace dbha::log
