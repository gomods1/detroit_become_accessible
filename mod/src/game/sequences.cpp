#include "game/sequences.h"

#include <windows.h>

#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>

#include "core/hooks.h"
#include "core/log.h"

namespace dbha::sequences {
namespace {

// RVAs (build ecf52321..., PATCH_TARGETS.md; names verified with tools/frida/seqevents.js, 2026-11-28).
constexpr uintptr_t kRvaSeqEvent = 0x715ce0;     // FUN_140715ce0(twitch, uint32** handle, const char* event)
constexpr uintptr_t kRvaResolve = 0x579250;      // FUN_140579250(handle, 0, typeId, 0, 0) -> object
constexpr uintptr_t kRvaResolveDflt = 0x578f50;  // FUN_140578f50() -> default object
constexpr uintptr_t kRvaTypeId = 0x1e9d6c4;      // DAT_141e9d6c4 (uint32), the type id passed to the resolver

using SeqEventFn = void(__fastcall*)(void* twitch, uint32_t** handle, const char* ev);
using ResolveFn = uint8_t*(__fastcall*)(uint32_t* handle, int, uint32_t type, int, int);
using ResolveDfltFn = uint8_t*(__fastcall*)();
SeqEventFn o_SeqEvent = nullptr;

std::mutex g_mu;
std::vector<Event> g_started;  // g_mu
std::vector<std::string> g_videos;  // g_mu
// Videos are opened when a level loads (every TV channel at once, 04K motel): a video counts as shown when its frames
// start advancing after a pause. HBINK -> fingerprint, and when it last advanced.
struct Playing {
    std::string id;
    DWORD last = 0;
};
std::map<void*, Playing> g_handles;  // g_mu
constexpr DWORD kIdleMs = 1500;

using BinkNextFrameFn = void(__stdcall*)(void* bink);
BinkNextFrameFn o_BinkNextFrame = nullptr;
using BinkCloseFn = void(__stdcall*)(void* bink);
BinkCloseFn o_BinkClose = nullptr;

void __stdcall My_BinkNextFrame(void* bink) {
    {
        std::lock_guard lk(g_mu);
        auto it = g_handles.find(bink);
        if (it != g_handles.end()) {
            DWORD now = GetTickCount();
            if (!it->second.id.empty() && (it->second.last == 0 || now - it->second.last > kIdleMs) &&
                g_videos.size() < 64)
                g_videos.push_back(it->second.id);
            it->second.last = now;
        }
    }
    o_BinkNextFrame(bink);
}

void __stdcall My_BinkClose(void* bink) {
    {
        std::lock_guard lk(g_mu);
        g_handles.erase(bink);
    }
    o_BinkClose(bink);
}

// BinkOpen(const char* name, U32 flags) from bink2w64.dll; with BINKFILEHANDLE (0x00800000) `name` is a handle.
using BinkOpenFn = void*(__stdcall*)(const char* name, uint32_t flags);
BinkOpenFn o_BinkOpen = nullptr;

bool CopyCString(const char* p, char* out, size_t cap) {
    __try {
        size_t i = 0;
        for (; i + 1 < cap && p[i]; ++i) out[i] = p[i];
        out[i] = 0;
        return i > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A video opened from memory (BINKFROMMEMORY 0x04000000: the game streams it from its archives) has no name:
// it is identified by its Bink 2 header ("KB2j", size +4, frames +8, width +20, height +24) as
// "<w>x<h>_<frames>f_<FNV-1a of the first 64 bytes, 8 hex digits>". Stable per video, any language.
bool Fingerprint(const char* p, char* out, size_t cap) {
    __try {
        const auto* u = reinterpret_cast<const uint8_t*>(p);
        if (u[0] != 'K' || u[1] != 'B' || u[2] != '2') return false;
        uint32_t frames = *reinterpret_cast<const uint32_t*>(u + 8);
        uint32_t w = *reinterpret_cast<const uint32_t*>(u + 20), h = *reinterpret_cast<const uint32_t*>(u + 24);
        uint32_t hash = 2166136261u;
        for (int i = 0; i < 64; ++i) hash = (hash ^ u[i]) * 16777619u;
        sprintf_s(out, cap, "%ux%u_%uf_%08x", w, h, frames, hash);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* __stdcall My_BinkOpen(const char* name, uint32_t flags) {
    char buf[260] = {};
    std::string base;
    if (name && (flags & 0x04000000)) {
        if (Fingerprint(name, buf, sizeof buf)) base = buf;
    } else if (name && !(flags & 0x00800000) && CopyCString(name, buf, sizeof buf)) {
        base = buf;
        size_t slash = base.find_last_of("/\\");
        if (slash != std::string::npos) base = base.substr(slash + 1);
        size_t dot = base.rfind('.');
        if (dot != std::string::npos) base.resize(dot);
    }
    void* h = o_BinkOpen(name, flags);
    LOG("video: BinkOpen flags %#x -> '%s' (%p)", flags, base.c_str(), h);
    if (h) {
        std::lock_guard lk(g_mu);
        g_handles[h] = {base, 0};
    }
    return h;
}

// *(*(p)) as a C string: p points to a QDString pointer whose first field is the char*.
const char* QdName(uint8_t* field) {
    auto* qs = *reinterpret_cast<const char* const* const*>(field);
    if (!qs) return "";
    const char* c = *qs;
    return c ? c : "";
}

// Copies the sequence and movie names; false on any fault. No C++ objects here (SEH).
bool ReadNames(uint32_t** handle, char* seq, size_t seqCap, char* movie, size_t movieCap,
               uintptr_t* objOut = nullptr, uintptr_t* seqOut = nullptr) {
    __try {
        uint32_t* h = *handle;
        if (!h) return false;
        uint8_t* obj = nullptr;
        if (((*h >> 29) & 1) == 0) {
            auto resolve = reinterpret_cast<ResolveFn>(hooks::Base() + kRvaResolve);
            obj = resolve(h, 0, *reinterpret_cast<uint32_t*>(hooks::Base() + kRvaTypeId), 0, 0);
        } else {
            obj = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(h) + 0x30);
            if (!obj) obj = reinterpret_cast<ResolveDfltFn>(hooks::Base() + kRvaResolveDflt)();
        }
        if (!obj) return false;
        const char* m = QdName(*reinterpret_cast<uint8_t**>(obj + 0x10) + 0x20);
        uint8_t* seqObj = *reinterpret_cast<uint8_t**>(obj + 0x1b8);
        const char* s = seqObj ? QdName(*reinterpret_cast<uint8_t**>(seqObj + 0x10) + 0x20) : "";
        strncpy_s(seq, seqCap, s, _TRUNCATE);
        strncpy_s(movie, movieCap, m, _TRUNCATE);
        if (objOut) *objOut = reinterpret_cast<uintptr_t>(obj);
        if (seqOut) *seqOut = reinterpret_cast<uintptr_t>(seqObj);
        return seq[0] != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void (*g_safePoint)() = nullptr;
std::mutex g_watchMu;
std::string g_watchPart;                    // dev: sequence name part to watch
uintptr_t g_watchObj = 0, g_watchSeq = 0, g_watchHandle = 0;

void __fastcall My_SeqEvent(void* twitch, uint32_t** handle, const char* ev) {
    if (ev && handle && strcmp(ev, "StartMovie") == 0) {
        char seq[160], movie[64];
        uintptr_t obj = 0, seqObj = 0;
        if (ReadNames(handle, seq, sizeof seq, movie, sizeof movie, &obj, &seqObj)) {
            {
                std::lock_guard lk(g_mu);
                if (g_started.size() < 256) g_started.push_back({Short(seq), movie, GetTickCount()});
            }
            std::lock_guard lk(g_watchMu);
            if (!g_watchPart.empty() && strstr(seq, g_watchPart.c_str())) {
                g_watchObj = obj;
                g_watchSeq = seqObj;
                g_watchHandle = reinterpret_cast<uintptr_t>(*handle);
                g_watchPart.clear();
                LOG("seqwatch: %s/%s obj %llx seq %llx handle %llx", seq, movie, (unsigned long long)obj,
                    (unsigned long long)seqObj, (unsigned long long)g_watchHandle);
            }
        }
    }
    o_SeqEvent(twitch, handle, ev);
    if (g_safePoint) g_safePoint();
}

}  // namespace

void SetSafePoint(void (*fn)()) { g_safePoint = fn; }

void DevWatch(const std::string& part) {
    std::lock_guard lk(g_watchMu);
    g_watchPart = part;
    LOG("seqwatch: waiting for a clip of a sequence containing '%s'", part.c_str());
}

namespace {
bool CopyBytes(uintptr_t p, uint8_t* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(p), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

void DevDump(const std::string& tag) {
    uintptr_t ptrs[3];
    {
        std::lock_guard lk(g_watchMu);
        ptrs[0] = g_watchObj, ptrs[1] = g_watchSeq, ptrs[2] = g_watchHandle;
    }
    static const char* kNames[] = {"obj", "seq", "handle"};
    for (int k = 0; k < 3; ++k) {
        uint8_t b[0x600];
        if (!ptrs[k] || !CopyBytes(ptrs[k], b, sizeof b)) {
            LOG("seqdump %s %s: unreadable", tag.c_str(), kNames[k]);
            continue;
        }
        for (size_t row = 0; row < sizeof b; row += 0x20) {
            char line[0x20 * 2 + 1];
            for (size_t i = 0; i < 0x20; ++i) sprintf_s(line + i * 2, 3, "%02x", b[row + i]);
            LOG("seqdump %s %s +%03zx %s", tag.c_str(), kNames[k], row, line);
        }
    }
}

std::string Short(const std::string& full) {
    std::string s = full;
    if (s.size() > 8 && _strnicmp(s.c_str(), "Detroit_", 8) == 0) s = s.substr(8);  // also "DETROIT_sM…"
    if (s.size() > 2 && s[0] == 's' && isupper((unsigned char)s[1])) return s;   // shared: no chapter part
    size_t us = s.find('_');
    if (us == std::string::npos) return s;
    std::string code = s.substr(0, us);
    // the sequence's own name starts with "s" + a capital after the chapter title ("ON_THE_RUN_sMotelWakeup")
    for (size_t i = us; i + 2 < s.size(); ++i)
        if (s[i] == '_' && s[i + 1] == 's' && isupper((unsigned char)s[i + 2])) return code + "_" + s.substr(i + 1);
    return s;
}

void Init() {
    hooks::Install(kRvaSeqEvent, &My_SeqEvent, &o_SeqEvent, "sequence events (cinematics)");
    if (HMODULE bink = GetModuleHandleW(L"bink2w64.dll"))
        if (void* open = (void*)GetProcAddress(bink, "BinkOpen"))
        {
            hooks::CreateAt(open, (void*)&My_BinkOpen, (void**)&o_BinkOpen, "BinkOpen (videos)");
            if (void* next = (void*)GetProcAddress(bink, "BinkNextFrame"))
                hooks::CreateAt(next, (void*)&My_BinkNextFrame, (void**)&o_BinkNextFrame, "BinkNextFrame");
            if (void* close = (void*)GetProcAddress(bink, "BinkClose"))
                hooks::CreateAt(close, (void*)&My_BinkClose, (void**)&o_BinkClose, "BinkClose");
        }
}

std::vector<std::string> TakeVideos() {
    std::lock_guard lk(g_mu);
    std::vector<std::string> v;
    v.swap(g_videos);
    return v;
}

std::vector<Event> TakeStarted() {
    std::lock_guard lk(g_mu);
    std::vector<Event> v;
    v.swap(g_started);
    return v;
}

}  // namespace dbha::sequences
