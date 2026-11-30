#include "core/speech.h"

#include <windows.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

#include "core/devflags.h"
#include "core/log.h"
#include "core/history.h"
#include "core/text.h"

namespace dbha::speech {
namespace {

// Prism 0.18.x C API, resolved at runtime (cdecl, UTF-8, 1-byte bool). prism_init(NULL) sidesteps the versioned
// PrismConfig struct entirely (template 8: a mismatched struct binding corrupts memory).
using fn_init = void*(__cdecl*)(void*);
using fn_shutdown = void(__cdecl*)(void*);
using fn_create_best = void*(__cdecl*)(void*);
using fn_free = void(__cdecl*)(void*);
using fn_name = const char*(__cdecl*)(void*);
using fn_features = uint64_t(__cdecl*)(void*);
using fn_speak = int(__cdecl*)(void*, const char*, bool);
using fn_stop = int(__cdecl*)(void*);
using fn_errstr = const char*(__cdecl*)(int);

struct Api {
    fn_init init{};
    fn_shutdown shutdown{};
    fn_create_best create_best{};
    fn_free free_{};
    fn_name name{};
    fn_features features{};
    fn_speak speak{};
    fn_speak output{};
    fn_stop stop{};
    fn_errstr errstr{};
} P;

constexpr uint64_t SUPPORTS_SPEAK = 1ull << 2, SUPPORTS_OUTPUT = 1ull << 5, SUPPORTS_STOP = 1ull << 7;

struct Item {
    std::string text;
    bool interrupt = false;
    bool stop = false;
};

std::mutex mu;
std::condition_variable cv;
std::deque<Item> q;
std::thread worker;
std::atomic<bool> running{false};
std::string backendName = "none";

bool LoadPrism() {
    std::wstring path = log::Dir() + L"prism.dll";
    HMODULE h = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!h) {
        LOG("speech: prism.dll not loaded from %s (error %lu)", log::Utf8(path).c_str(), GetLastError());
        return false;
    }
#define R(f, n) P.f = reinterpret_cast<decltype(P.f)>(GetProcAddress(h, n))
    R(init, "prism_init");
    R(shutdown, "prism_shutdown");
    R(create_best, "prism_registry_create_best");
    R(free_, "prism_backend_free");
    R(name, "prism_backend_name");
    R(features, "prism_backend_get_features");
    R(speak, "prism_backend_speak");
    R(output, "prism_backend_output");
    R(stop, "prism_backend_stop");
    R(errstr, "prism_error_string");
#undef R
    if (!P.init || !P.create_best || !P.speak) {
        LOG("speech: prism.dll is missing expected exports");
        return false;
    }
    return true;
}

void Run() {
    if (!LoadPrism()) return;
    void* ctx = P.init(nullptr);
    if (!ctx) {
        LOG("speech: prism_init failed");
        return;
    }
    void* be = nullptr;
    uint64_t feats = 0;
    auto lastCreate = std::chrono::steady_clock::now() - std::chrono::seconds(10);
    auto ensure = [&]() {
        if (be) return true;
        auto now = std::chrono::steady_clock::now();
        if (now - lastCreate < std::chrono::seconds(3)) return false;  // rate-limited recovery
        lastCreate = now;
        be = P.create_best(ctx);  // returned already initialized
        if (!be) {
            LOG("speech: prism_registry_create_best returned null");
            return false;
        }
        feats = P.features ? P.features(be) : SUPPORTS_SPEAK;
        {
            std::lock_guard lk(mu);
            backendName = P.name ? P.name(be) : "?";
        }
        LOG("speech: backend %s (features %#llx)", backendName.c_str(), (unsigned long long)feats);
        return true;
    };
    ensure();
    while (running) {
        Item it;
        {
            std::unique_lock lk(mu);
            cv.wait(lk, [] { return !q.empty() || !running; });
            if (!running) break;
            it = std::move(q.front());
            q.pop_front();
        }
        if (!ensure()) continue;
        int err = 0;
        if (it.stop) {
            if ((feats & SUPPORTS_STOP) && P.stop) err = P.stop(be);
        } else if ((feats & SUPPORTS_OUTPUT) && P.output) {
            err = P.output(be, it.text.c_str(), it.interrupt);
        } else {
            err = P.speak(be, it.text.c_str(), it.interrupt);
        }
        if (err != 0) {
            LOG("speech: Prism error %s - recreating backend", P.errstr ? P.errstr(err) : std::to_string(err).c_str());
            if (P.free_) P.free_(be);
            be = nullptr;
        }
    }
    if (be && P.free_) P.free_(be);
    if (P.shutdown) P.shutdown(ctx);
}

// dev flag speech_log_only (dev_flags.txt): lines are only logged, no speech backend is loaded (development runs:
// the fallback SAPI voice was slow and cost processing time, 2026-11-30).
bool g_logOnly = false;

void Push(const std::string& clean, bool interrupt) {
    if (g_logOnly) return;
    std::lock_guard lk(mu);
    if (interrupt) q.clear();
    q.push_back({clean, interrupt, false});
    cv.notify_one();
}

}  // namespace

void Init() {
    g_logOnly = devflags::On("speech_log_only");
    if (g_logOnly) {
        LOG("speech: log only (dev flag speech_log_only)");
        return;
    }
    if (running.exchange(true)) return;
    worker = std::thread(Run);
}

void Shutdown() {
    if (!running.exchange(false)) return;
    cv.notify_all();
    if (worker.joinable()) worker.join();
}

void Say(const std::string& utf8, bool interrupt) {
    std::string s = text::Clean(utf8);
    if (s.empty()) return;
    LOG("Spoke: %s", s.c_str());
    Push(s, interrupt);
}

static void (*g_observer)(const std::string&) = nullptr;
void SetObserver(void (*fn)(const std::string&)) { g_observer = fn; }

void SayEvent(const std::string& utf8) {
    std::string s = text::Clean(utf8);
    if (s.empty()) return;
    LOG("Spoke (event): %s", s.c_str());
    log::Event(s);
    history::Add(history::kEvents, s);
    Push(s, false);
    if (g_observer) g_observer(s);
}

void Stop() {
    if (g_logOnly) return;
    std::lock_guard lk(mu);
    q.clear();
    q.push_back({{}, false, true});
    cv.notify_one();
}

std::string BackendName() {
    std::lock_guard lk(mu);
    return backendName;
}

}  // namespace dbha::speech
