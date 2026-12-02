// Load-time AS3 patch + ExternalInterface receiver. All RVAs: PATCH_TARGETS.md (build ecf52321...).
#include "game/as3bridge.h"
#include "game/uiframe.h"

#include <windows.h>

#include <MinHook.h>

#include <atomic>
#include <map>
#include <chrono>
#include <mutex>
#include <vector>

#include "core/devflags.h"
#include "core/hooks.h"
#include "core/log.h"
#include "game/abc.h"

namespace dbha::as3 {
namespace {

// Scaleform DoABC tag loader (FUN_140fd2710): allocates [hdr 0x28 | abc] through the global heap, stores the size at
// +0x18, reads the ABC with Stream::Read(stream, buf+0x28, size) and checks the result against +0x18.
constexpr uintptr_t kRvaGlobalHeapPtr = 0x29e9220;   // Scaleform global MemoryHeap*
constexpr uintptr_t kRvaAllocRet = 0xfd27d8;         // return address of heap->Alloc in the DoABC loader
constexpr uintptr_t kRvaStreamRead = 0x10c8fd0;      // FUN_1410c8fd0 Stream::ReadToBuffer(stream, dst, size)
constexpr uintptr_t kRvaReadRet = 0xfd284a;          // its return address in the DoABC loader
constexpr uintptr_t kRvaExtIfCall = 0xf5d0b0;        // AS3 ExternalInterface.call thunk (FUN_140f5d0b0); 0xef96d0 is AS2
constexpr size_t kMovieExtIfOffset = 0x248;          // MovieImpl::pExtIntfHandler

using AllocFn = void*(__fastcall*)(void* heap, size_t size, uint64_t flags);
using ReadFn = int(__fastcall*)(void* stream, uint8_t* dst, int size);
using ExtCallFn = void(__fastcall*)(void* ctx, void* result, int argc, void* argv);

AllocFn o_Alloc = nullptr;
ReadFn o_Read = nullptr;
ExtCallFn o_ExtCall = nullptr;

thread_local uint8_t* t_abcBuf = nullptr;
thread_local size_t t_abcCap = 0;

std::mutex g_mu;
std::map<std::string, std::vector<Handler>> g_handlers;

const std::vector<abc::Injection>& Injections() {
    static const std::vector<abc::Injection> v = {
        {"onFocus", "DBHA_focus", 0},
        {"QDF_show", "DBHA_show", 0},
        {"onPadUp", "DBHA_value", 0},    // MenuComponentSelection: every value change of a choice list, slider,
        {"onPadDown", "DBHA_value", 0},  // checkbox or dropdown goes through these (keys, wheel, clicks)
        {"show", "DBHA_popup", 0, "QDPopup"},
        // CyberLife survey questions (MENU_SURVEY_TADIDAS): SurveyPopup.show replaces QDPopup.show for its answer
        // lists; questions after the first come through QDF_next -> displayPopup -> show only.
        {"show", "DBHA_popup", 0, "SurveyPopup"},
        // The 01C chapter-end flowchart's disclaimer ("Este es el esquema del desarrollo de acciones...") overrides
        // show without calling QDPopup.show: only its OK button was read (2026-12-01).
        {"show", "DBHA_popup", 0, "Flowchart01CPopup"},
        // Police terminal (POLICEWORKS_INTERFACE_01, 03C): each case file page, and the "scan all files" entry.
        {"show", "DBHA_pwpage", 1, "MainDisplay"},
        {"show", "DBHA_pwscan", 0, "UpdatableListEntry"},
        // Flowchart (chapter select, chapter end): the checkpoint nodes are not menu components; selecting one
        // (arrows, FlowchartManager.selectCP) calls its select().
        {"select", "DBHA_focus", 0, "CheckpointComponent"},
        // Chapter end: each node newly reached lights up in turn (FlowchartManager._launchNextStateChange ->
        // _updateNodeStateDuringAnim(tween, node)); only this animation calls it.
        {"_updateNodeStateDuringAnim", "DBHA_fcnode", 2, "FlowchartManager"},
        // GLOBAL_ACTION_01: interaction / QTE prompts (one movie instance per prompt)
        {"QDF_initInteraction", "DBHA_iinit", 1, "GLOBAL_ACTION_01"},
        {"QDF_onShowInteraction", "DBHA_ishow", 0, "GLOBAL_ACTION_01"},
        {"QDF_onStart", "DBHA_istart", 0, "GLOBAL_ACTION_01"},
        {"QDF_KE_onWin", "DBHA_iwin", 0, "GLOBAL_ACTION_01"},
        {"QDF_KE_onLose", "DBHA_ilose", 0, "GLOBAL_ACTION_01"},
        {"QDF_KE_onHide", "DBHA_ihide", 0, "GLOBAL_ACTION_01"},
        {"QDF_clearInteraction", "DBHA_iclear", 0, "GLOBAL_ACTION_01"},
        {"QDF_update", "DBHA_iupdate", 1, "GLOBAL_ACTION_01"},
        {"QDF_setProgressValue", "DBHA_iprogress", 1, "GLOBAL_ACTION_01"},
        // The mod's settings page in the game's Options (features/settings): the objects it needs, protected
        // members included. QDF_OnInitialize also keeps its DBHA_trace call (chain).
        // Built when the player opens Options (QDF_onShow), never during a level load: a hang (session 28, 1 of
        // 21 pause-menu loops) came while the main menu's options movie was built at QDF_OnInitialize.
        {"QDF_onShow", "DBHA_optinit", 1, "MENU_OPTIONS_01", {"_menu"}, true},
        {"show", "DBHA_optmain", 0, "MenuMainOptions", {"_list", "_menuButtons", "_onButtonValidate"}},
        {"setInitVars", "DBHA_optpage", 0, "MenuOptionsPage", {"_list", "_container"}},
        {"_changeChoice", "DBHA_choice", 1, "MenuChoicesList_v2", {"_data"}},
        // Discovery: every other C++ -> AS3 entry point (QDF_*), with its first argument.
        {"QDF_*", "DBHA_trace", 1},
    };
    // Crash bisecting (dev_flags.txt): "skip_<callback>" leaves that callback's injections out ("skip_DBHA_trace").
    static const std::vector<abc::Injection> used = [] {
        std::vector<abc::Injection> u;
        for (auto& in : v)
            if (!devflags::On(("skip_" + in.callback).c_str())) u.push_back(in);
            else LOG("as3: injection %s -> %s skipped (dev flag)", in.methodName.c_str(), in.callback.c_str());
        return u;
    }();
    return used;
}

void* __fastcall My_Alloc(void* heap, size_t size, uint64_t flags) {
    uintptr_t ra = reinterpret_cast<uintptr_t>(_ReturnAddress());
    if (ra != hooks::Base() + kRvaAllocRet) return o_Alloc(heap, size, flags);
    size_t extra = 64 * 1024 + size / 8;  // room for the injected code and pool entries
    auto* p = static_cast<uint8_t*>(o_Alloc(heap, size + extra, flags));
    t_abcBuf = p;
    t_abcCap = p ? size + extra : 0;
    return p;
}

int __fastcall My_Read(void* stream, uint8_t* dst, int size) {
    int got = o_Read(stream, dst, size);
    uintptr_t ra = reinterpret_cast<uintptr_t>(_ReturnAddress());
    if (ra != hooks::Base() + kRvaReadRet) return got;
    if (devflags::On("no_abc")) return got;
    uint8_t* hdr = dst - 0x28;
    if (hdr != t_abcBuf || got != size) {
        LOG("as3: DoABC read without our allocation (buf %p, expected %p) - not patched", hdr, t_abcBuf);
        return got;
    }
    size_t cap = t_abcCap - 0x2f;  // the loader allocated size + 0x2f + our extra
    t_abcBuf = nullptr;
    std::vector<uint8_t> out;
    auto r = abc::Patch(dst, size_t(size), Injections(), out);
    if (!r.ok) {
        LOG("as3: ABC parse failed (%s) - movie left unpatched", r.error.c_str());
        return got;
    }
    if (r.patchedMethods == 0) return got;
    if (out.size() > cap) {
        LOG("as3: patched ABC too large (%zu > %zu) - movie left unpatched", out.size(), cap);
        return got;
    }
    memcpy(dst, out.data(), out.size());
    *reinterpret_cast<uint32_t*>(hdr + 0x18) = uint32_t(out.size());
    LOG("as3: patched ABC %d -> %zu bytes, %d methods", size, out.size(), r.patchedMethods);
    return int(out.size());
}

bool ReadRc(const void* node, uint32_t* out) {
    __try {
        *out = *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(node) + 8) & 0x3fffff;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadU32(const void* a, uint32_t* out) {
    __try {
        *out = *static_cast<const uint32_t*>(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// rcwatch: one frame per ExternalInterface call (calls nest: a handler's Invoke can run injected AS3 again).
struct Probe {
    char name[32] = {};
    void* p[4] = {};
    int kind[4] = {};
    uint32_t entry[4] = {}, exit[4] = {};
    int n = 0;
};
thread_local std::vector<Probe> t_probes;

void Dispatch(void* movie, const char* name, const gfx::Value* args, unsigned argc) {
    // Crash bisecting: the injected calls still run, the mod does nothing with them.
    static const bool noop = devflags::On("noop_handlers");
    // Crash hunt (dev flag rcwatch): refcounts of the object arguments at handler entry and exit (see My_ExtCall).
    static const bool rcwatch = devflags::On("rcwatch");
    Probe* probe = rcwatch && !t_probes.empty() ? &t_probes.back() : nullptr;
    if (probe) {
        strncpy_s(probe->name, name ? name : "?", _TRUNCATE);
        for (unsigned i = 0; i < argc && i < 4; ++i)
            if ((args[i].type & 0x40) && gfx::KindOf(args[i]) >= gfx::kObject && args[i].data) {
                probe->p[probe->n] = args[i].data;
                probe->kind[probe->n] = gfx::KindOf(args[i]);
                ReadRc(args[i].data, &probe->entry[probe->n]);
                probe->exit[probe->n] = probe->entry[probe->n];
                ++probe->n;
            }
    }
    // By index: nested calls during the handlers may grow (move) the frame stack.
    // Managed strings (node: char* +0, refcount +0x18): the same constant tag string arrives at every call of a
    // method; its count must not drift from call to call.
    if (rcwatch) {
        static std::map<const void*, uint32_t> seen;
        static int logs = 0;
        for (unsigned i = 0; i < argc && i < 4; ++i) {
            if (!(args[i].type & 0x40) || gfx::KindOf(args[i]) != gfx::kString || !args[i].data) continue;
            uint32_t rc = 0;
            if (!ReadU32(static_cast<const uint8_t*>(args[i].data) + 0x18, &rc)) continue;
            auto it = seen.find(args[i].data);
            if (it == seen.end()) {
                seen[args[i].data] = rc;
            } else if (it->second != rc) {
                if (logs++ < 300)
                    LOG("rcwatch: string arg%u '%s' node %p refcount %u -> %u (%s)", i,
                        gfx::ToString(args[i]).c_str(), args[i].data, it->second, rc, name ? name : "?");
                it->second = rc;
            }
        }
    }
    struct OnExit {
        size_t idx;
        ~OnExit() {
            if (idx == size_t(-1) || idx >= t_probes.size()) return;
            Probe& pr = t_probes[idx];
            for (int i = 0; i < pr.n; ++i) ReadRc(pr.p[i], &pr.exit[i]);
        }
    } onExit{probe ? t_probes.size() - 1 : size_t(-1)};
    if (noop) return;
    for (unsigned i = 0; i < argc && i < 4; ++i)  // which movie this interface belongs to (held-value registry)
        if (args[i].type & 0x40) gfx::NoteMovie(args[i].pObjectInterface, movie);
    if (!name || strncmp(name, "DBHA_", 5) != 0) return;  // e.g. the game's dead QDF_RegisterForScript call
    if (argc >= 2 && gfx::KindOf(args[1]) == gfx::kString) {  // "<movie>.<method>" tag
        std::string tag = gfx::ToString(args[1]);
        size_t dot = tag.find('.');
        // QD_UI_DATA is a helper class shared by every movie, not a movie name.
        if (dot != std::string::npos && dot > 0 && tag.rfind("QD_UI_DATA", 0) != 0)
            uiframe::NameMovie(movie, tag.substr(0, dot));
    }
    std::vector<Handler> hs;
    {
        std::lock_guard lk(g_mu);
        auto it = g_handlers.find(name);
        if (it != g_handlers.end()) hs = it->second;
    }
    {
        std::unique_lock mk(uiframe::Lock(), std::chrono::milliseconds(200));  // see uiframe::Lock
        if (!mk.owns_lock()) {
            static int n = 0;
            if (n++ < 20) LOG("as3: %s skipped (a movie is being destroyed)", name);
            hs.clear();
        }
        for (auto& h : hs) {
            try { h(movie, args, argc); } catch (...) { LOG("as3: handler %s threw", name); }
        }
    }
    if (hs.empty()) {
        static int n = 0;
        if (n++ < 20) LOG("as3: unhandled %s (%u args)", name, argc);
    }
}

// The game installs no Scaleform ExternalInterface handler (MovieImpl+0x248 stays null), so the mod installs its own:
// a static RefCountImpl-shaped object {vtable, refcount} whose vtable is {virtual dtor, Callback}. Its refcount is
// huge so the movie's Release never frees it.
struct FakeHandler;
void __fastcall FH_Dtor(FakeHandler*, unsigned) {}
void __fastcall FH_Callback(FakeHandler*, void* movie, const char* name, const gfx::Value* args, unsigned argc) {
    uiframe::CallbackScope scope(movie);
    gfx::Note(name, movie);
    Dispatch(movie, name, args, argc);
}
void* g_fhVtable[2] = {(void*)FH_Dtor, (void*)FH_Callback};
struct FakeHandler {
    void** vtable = g_fhVtable;
    int64_t refCount = 0x40000000;
} g_handler;

// movie = *(*(*(ctx+0x28)+0x98)+0x300)+0x10 (FUN_140f5d0b0); its handler pointer is at movie+0x248.
void** HandlerSlot(void* ctx) {
    __try {
        auto rd = [](void* p, size_t o) { return *reinterpret_cast<void**>(static_cast<uint8_t*>(p) + o); };
        void* movie = rd(rd(rd(rd(ctx, 0x28), 0x98), 0x300), 0x10);
        return reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + kMovieExtIfOffset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void __fastcall My_ExtCall(void* ctx, void* result, int argc, void* argv) {
    void** slot = HandlerSlot(ctx);
    if (!slot) return o_ExtCall(ctx, result, argc, argv);
    // AS3 run while a movie is being destroyed (the game calls QDF_* methods from its teardown): with a handler the
    // thunk wraps dying objects into GFx values (AddRef + Release) while the AS3 collector tears the movie down, and
    // that Release pushes a node of the collector's kill list onto a root list (AV in the collector exe+0x10543a0;
    // 2026-11-28 dump: root list 0 = one freed node, next = null). The mod has nothing to do there: run the call
    // as if no handler were installed (the thunk then only sets the result to undefined).
    if (uiframe::InMovieDestructor()) {
        static volatile LONG n = 0;
        if (InterlockedIncrement(&n) <= 20) LOG("as3: ExternalInterface call during a movie destructor ignored");
        gfx::Note("extcall ignored (dtor)", ctx);
        void* saved = *slot;
        *slot = nullptr;
        o_ExtCall(ctx, result, argc, argv);
        if (!*slot) *slot = saved;
        return;
    }
    if (!*slot) {
        *slot = &g_handler;
        // Prompt movies get their slot cleared again and again: log only the first installs.
        static volatile LONG installs = 0;
        if (InterlockedIncrement(&installs) <= 40) LOG("as3: installed ExternalInterface handler on movie %p", (void*)slot);
    }
    static const bool rcwatch = devflags::On("rcwatch");
    if (!rcwatch) return o_ExtCall(ctx, result, argc, argv);
    t_probes.emplace_back();
    o_ExtCall(ctx, result, argc, argv);
    Probe pr = t_probes.back();
    t_probes.pop_back();
    // Balanced: the handler leaves the count as it found it (exit == entry) and the thunk then drops its own
    // reference (after == exit - 1). Anything else is logged.
    static std::atomic<int> logs{0}, calls{0};
    ++calls;
    for (int i = 0; i < pr.n; ++i) {
        uint32_t after = 0;
        ReadRc(pr.p[i], &after);
        if ((pr.exit[i] != pr.entry[i] || after + 1 != pr.exit[i]) && logs++ < 300)
            LOG("rcwatch: %s arg %p kind %d entry %u exit %u after %u (call %d)", pr.name, pr.p[i], pr.kind[i],
                pr.entry[i], pr.exit[i], after, calls.load());
    }
}

}  // namespace

void On(const std::string& cb, Handler h) {
    std::lock_guard lk(g_mu);
    g_handlers[cb].push_back(std::move(h));
}

void Install() {
    uintptr_t base = hooks::Base();
    void* heap = nullptr;
    for (int i = 0; i < 2000 && !(heap = *reinterpret_cast<void**>(base + kRvaGlobalHeapPtr)); ++i) Sleep(5);
    if (!heap) {
        LOG("as3: Scaleform global heap not created after 10 s - AS3 bridge disabled");
        return;
    }
    void* alloc = (*reinterpret_cast<void***>(heap))[0x50 / 8];
    hooks::CreateAt(alloc, (void*)My_Alloc, (void**)&o_Alloc, "Scaleform heap Alloc");
    hooks::Create(kRvaStreamRead, (void*)My_Read, (void**)&o_Read, "Scaleform Stream::Read (DoABC)");
    hooks::Create(kRvaExtIfCall, (void*)My_ExtCall, (void**)&o_ExtCall, "AS3 ExternalInterface.call");
}

}  // namespace dbha::as3
