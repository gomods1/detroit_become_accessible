#pragma once
#include <cstdint>
#include <functional>
#include <chrono>
#include <mutex>
#include <string>

// The game's UI thread, once per frame: a hook on Scaleform MovieImpl::Advance (vtable +0xC0, exe+0x10a88b0,
// verified 2026-11-25 by call counts + decompilation). Callbacks run after the movie advanced, on the thread that
// owns the movies, so they may use the gfx::Value API. Called once per advanced movie; callbacks must be cheap when
// idle.
namespace dbha::uiframe {

void Install();  // before hooks::EnableAll
void On(std::function<void(void* movie)> cb);
// The movie's name as seen in AS3 call tags ("MENU_CHAPTERS_01"), for the destruction log.
void NameMovie(void* movie, const std::string& name);
// Movies are destroyed on another thread (verified 2026-11-25), sometimes without QDF_OnRelease / QDF_Kill. The
// deleting destructor (vtable slot 0 = exe+0x10b23d0) bumps a per-address generation; whoever holds a gfx::Value
// records Generation(movie) and drops the Value once it differs (the hook has already released the mod's values of
// that movie: gfx::ReleaseForMovie).
uint32_t Generation(void* movie);
// The movie lock: held by every mod callback (Advance callbacks, AS3 ExternalInterface handlers) and every gfx
// reference-count operation, and briefly by the movie destructor hook while it bumps the generation. So no mod code
// is ever in the middle of touching a movie's values while another thread starts destroying that movie, and none
// touches it afterwards. (A Release racing the loader thread's destruction corrupted Scaleform's GC root list:
// AV in the AS3 collector exe+0x10543a0 during a level load, 2026-11-27.) Recursive: callbacks nest.
std::recursive_timed_mutex& Lock();
// The thread that advances the movies (0 until the first Advance), and whether the caller runs inside a movie's
// Advance (its AS3 calls and the mod's frame callbacks) or the movie destructor hook (which releases the mod's
// values of the dying movie on its own thread): the only places the mod may touch AS3 values.
unsigned long UiThread();
bool InGameCallback();
bool InMovieDestructor();  // inside the destructor hook (this thread)
// Marks a game -> AS3 call the mod is told about (ExternalInterface) as a game callback for InGameCallback: the game
// may run a movie's AS3 outside Advance (on the thread that owns that movie at the time).
struct CallbackScope {
    explicit CallbackScope(void* movie);
    ~CallbackScope();
    void* prev;
};
// Movie affinity (load crash root cause, session 10, 2026-11-28): movies advance on the render thread, but the game
// also runs a movie's AS3 on the main thread (QDF_* calls before a level load, teardown). The mod may therefore touch
// a movie's AS3 objects only while that very movie runs on this thread: its Advance, its own calls into the mod
// (ExternalInterface), its destructor. Current() is that movie (null elsewhere). Frame callbacks get the advancing
// movie and must handle only that movie's objects; gfx refuses (and logs) access to any other movie's objects.
void* Current();

}  // namespace dbha::uiframe
