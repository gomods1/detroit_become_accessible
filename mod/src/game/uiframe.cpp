#include "game/uiframe.h"
#include "game/gfx.h"

#include <windows.h>

#include <atomic>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/hooks.h"
#include "core/crash.h"
#include "core/log.h"

#include <thread>

namespace dbha::uiframe {
namespace {

constexpr uintptr_t kRvaMovieAdvance = 0x10a88b0;  // float MovieImpl::Advance(movie, float dt, int catchUp, bool capture)

using AdvanceFn = float(__fastcall*)(void* movie, float dt, int catchUp, bool capture);
AdvanceFn o_Advance = nullptr;
constexpr uintptr_t kRvaMovieDtor = 0x10b23d0;  // MovieImpl deleting destructor (this, flags)
using DtorFn = void*(__fastcall*)(void* movie, unsigned long long flags);
DtorFn o_Dtor = nullptr;
std::mutex g_genMu;
std::unordered_map<void*, uint32_t> g_gen;
std::vector<std::function<void(void*)>> g_cbs;  // registered before the hook is enabled; never changed after

std::recursive_timed_mutex g_movieMu;

std::mutex g_nameMu;
std::unordered_map<void*, std::string> g_names;  // movie -> its AS3 root name, when the bridge has seen it

std::string NameOf(void* movie) {
    std::lock_guard lk(g_nameMu);
    auto it = g_names.find(movie);
    return it == g_names.end() ? "?" : it->second;
}

void Run(void* movie) {
    // A movie destructor holds the lock (another thread): skip this frame rather than wait for it.
    std::unique_lock lk(g_movieMu, std::try_to_lock);
    if (!lk.owns_lock()) return;
    gfx::FlushDeferred(movie);
    for (auto& cb : g_cbs) {
        try {
            cb(movie);
        } catch (...) {
            static int n = 0;
            if (n++ < 10) LOG("uiframe: callback threw");
        }
    }
}

std::atomic<unsigned> g_calls{0};
std::atomic<DWORD> g_lastAdvance{0};
std::atomic<DWORD> g_mainThread{0};

// Hang watchdog: the UI advances every frame on the main thread; if it stops for 10 s (a deadlock, e.g. with a mod
// lock) log where the main thread is stuck and write a dump, once per stall.
void Watchdog() {
    bool reported = false;
    for (;;) {
        Sleep(1000);
        DWORD last = g_lastAdvance, tid = g_mainThread;
        if (!last || !tid) continue;
        if (GetTickCount() - last < 10000) {
            reported = false;
            continue;
        }
        if (!reported) {
            reported = true;
            crash::ReportStuckThread(tid, "UI frame stalled for 10 s");
        }
    }
}

thread_local int t_inAdvance = 0;  // > 0 inside a movie's Advance (its AS3 code and the mod's callbacks)
thread_local bool t_inDtor = false;
thread_local void* t_movie = nullptr;  // the movie running on this thread (Current())

float __fastcall My_Advance(void* movie, float dt, int catchUp, bool capture) {
    ++t_inAdvance;
    struct Leave {
        void* prev;
        ~Leave() {
            --t_inAdvance;
            t_movie = prev;
        }
    } leave{t_movie};
    t_movie = movie;
    float r = o_Advance(movie, dt, catchUp, capture);
    ++g_calls;
    g_lastAdvance = GetTickCount();
    if (!g_mainThread) g_mainThread = GetCurrentThreadId();
    if (GetCurrentThreadId() != g_mainThread) {
        static std::atomic<int> n{0};
        if (n++ < 5) LOG("uiframe: movie %p advanced on thread %lu (UI thread %lu)", movie, GetCurrentThreadId(),
                         (unsigned long)g_mainThread);
    }
    static DWORD last = GetTickCount();
    if (GetTickCount() - last > 20000) {
        last = GetTickCount();
        LOG("uiframe: %u Advance calls in the last 20 s (thread %lu)", g_calls.exchange(0), GetCurrentThreadId());
    }
    Run(movie);
    return r;
}

void* __fastcall My_Dtor(void* movie, unsigned long long flags) {
    LOG("uiframe: movie %p %s destroyed (thread %lu)", movie, NameOf(movie).c_str(), GetCurrentThreadId());
    gfx::Note("movie destroyed", movie);
    // Held through the whole destructor: the movie's AS3 GC tears down while mod code on the main thread could
    // otherwise touch reference counts / call into AS3 at the same time (GC crash exe+0x10543a0, 2026-11-27).
    // Main-thread mod code only try-locks (skips) meanwhile, so this cannot deadlock against it.
    std::lock_guard mk(g_movieMu);
    t_inDtor = true;
    void* prevMovie = t_movie;
    t_movie = movie;
    gfx::ReleaseForMovie(movie);  // the mod's references first, while the movie is intact
    {
        std::lock_guard lk(g_genMu);
        ++g_gen[movie];
    }
    void* r = o_Dtor(movie, flags);
    t_inDtor = false;
    t_movie = prevMovie;
    gfx::Note("movie gone", movie);
    return r;
}

}  // namespace

uint32_t Generation(void* movie) {
    std::lock_guard lk(g_genMu);
    auto it = g_gen.find(movie);
    return it == g_gen.end() ? 0 : it->second;
}

void On(std::function<void(void*)> cb) { g_cbs.push_back(std::move(cb)); }
void NameMovie(void* movie, const std::string& name) {
    std::lock_guard lk(g_nameMu);
    g_names[movie] = name;
}
DWORD UiThread() { return g_mainThread; }
bool InGameCallback() { return t_inAdvance > 0 || t_inDtor; }
bool InMovieDestructor() { return t_inDtor; }
CallbackScope::CallbackScope(void* movie) : prev(t_movie) {
    ++t_inAdvance;
    t_movie = movie;
}
CallbackScope::~CallbackScope() {
    --t_inAdvance;
    t_movie = prev;
}
void* Current() { return t_movie; }
std::recursive_timed_mutex& Lock() { return g_movieMu; }

void Install() {
    hooks::Install(kRvaMovieAdvance, &My_Advance, &o_Advance, "Scaleform MovieImpl::Advance");
    hooks::Install(kRvaMovieDtor, &My_Dtor, &o_Dtor, "Scaleform MovieImpl deleting dtor");
    std::thread(Watchdog).detach();
}

}  // namespace dbha::uiframe
