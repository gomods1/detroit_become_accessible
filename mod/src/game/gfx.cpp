// Scaleform GFx::Value helpers over the game's AS3 ObjectInterface. Slots (vtable exe+0x19ff1d8, decompiled
// 2026-11-25): +0x08 ObjectAddRef(oi, Value*, pdata), +0x10 ObjectRelease(oi, Value*, pdata),
// +0x18 HasMember(oi, pdata, name, isdobj), +0x20 GetMember(oi, pdata, name, Value* out, isdobj),
// +0x28 SetMember(oi, pdata, name, const Value&, isdobj),
// +0x30 Invoke(oi, pdata, Value* result, name, const Value* args, size_t nargs, isdobj).
#include "game/gfx.h"
#include "game/uiframe.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <deque>
#include <chrono>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/crash.h"
#include "core/log.h"
#include "core/devflags.h"

namespace dbha::gfx {
namespace {

using ReleaseFn = void(__fastcall*)(void* oi, Value* v, void* pdata);
using GetMemberFn = bool(__fastcall*)(void* oi, void* pdata, const char* name, Value* out, bool isdobj);
using InvokeFn = bool(__fastcall*)(void* oi, void* pdata, Value* result, const char* name, const Value* args,
                                   size_t nargs, bool isdobj);

template <class F>
F Slot(void* oi, size_t off) {
    return reinterpret_cast<F>((*reinterpret_cast<void***>(oi))[off / 8]);
}

bool IsDObj(const Value& v) { return KindOf(v) == kDisplayObject; }

std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
    return s.substr(a, b - a);
}

// Recent reference-count / AS3 activity of the mod (lock-free ring), logged when the AS3 collector faults.
struct Activity {
    DWORD tick, tid;
    char op[32];  // a copy: callers pass transient names (the AS3 callback name)
    const void* p;
};
Activity g_ring[128];
std::atomic<unsigned> g_ringNext{0};

void LogActivity() {
    unsigned end = g_ringNext.load();
    LOG("CRASH: mod AS3 activity, oldest first (UI thread %lu):", uiframe::UiThread());
    for (unsigned i = end > 128 ? end - 128 : 0; i < end; ++i) {
        const Activity& a = g_ring[i % 128];
        LOG("  act %lu thread %lu %s %p", a.tick, a.tid, a.op, a.p);
    }
}

// Every AS3 call of the mod must run inside a movie's Advance or the movie destructor hook: the game's own Advance
// is not under the mod's lock, so a call from anywhere else races it.
void CheckThread(const char* op) {
    if (uiframe::InGameCallback()) return;
    static std::atomic<int> n{0};
    if (n++ < 5) {
        LOG("gfx: %s called outside the game's UI callbacks (thread %lu, UI thread %lu)", op, GetCurrentThreadId(),
            uiframe::UiThread());
        crash::LogBacktrace("gfx: off-thread call");
    }
}

}  // namespace

void Note(const char* op, const void* p) {
    unsigned i = g_ringNext++;
    Activity& a = g_ring[i % 128];
    a.tick = GetTickCount();
    a.tid = GetCurrentThreadId();
    strncpy_s(a.op, op ? op : "?", _TRUNCATE);
    a.p = p;
}

// Crash hunt (dev flag rcwatch): the GC refcount (node +8, low 22 bits) around the mod's own AddRef / Release.
static bool ReadRc(const void* node, uint32_t* out) {
    __try {
        *out = *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(node) + 8) & 0x3fffff;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
static void CheckRc(const char* op, void* data, uint32_t before, int expect) {
    uint32_t after = 0;
    if ((expect < 0 && before <= 1) || !ReadRc(data, &after)) return;  // a release to 0 may free the node
    if (int(after) - int(before) == expect) return;
    static std::atomic<int> n{0};
    if (n++ < 200) LOG("rcwatch: %s %p refcount %u -> %u (expected %+d)", op, data, before, after, expect);
}
static bool RcWatch() {
    static const bool on = devflags::On("rcwatch");
    return on;
}

static void ReleaseRaw(void* oi, Value* v, void* data) {
    CheckThread("Release");
    Note("release", data);
    uint32_t before = 0;
    bool watch = RcWatch() && (v->type & 0x0f) >= 8 && ReadRc(data, &before);  // objects only (strings: no GC node)
    __try {
        Slot<ReleaseFn>(oi, 0x10)(oi, v, data);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (watch) CheckRc("release", data, before, -1);
}

// Held values: every Value the mod AddRef'd is linked into its movie's external-value list. A movie's destructor
// walks that list; a node the mod cleared or freed while still linked crashed the AS3 GC (exe+0x10543a0, null data,
// 2026-11-27/28). So the movie destructor first releases every value the mod holds for it, the normal way, while
// the movie is intact (ReleaseForMovie), and nothing is cleared while linked otherwise.
std::mutex g_regMu;
std::unordered_set<Value*> g_held;               // g_regMu
std::unordered_map<void*, void*> g_oiMovie;      // ObjectInterface -> movie (g_regMu)

void NoteMovie(void* oi, void* movie) {
    if (!oi || !movie) return;
    std::lock_guard lk(g_regMu);
    auto [it, added] = g_oiMovie.emplace(oi, movie);
    if (!added && it->second != movie) {
        static int n = 0;
        if (n++ < 10) LOG("gfx: ObjectInterface %p seen in movie %p, before in %p", oi, movie, it->second);
        it->second = movie;
    }
}

static void Unregister(Value* v) {
    std::lock_guard lk(g_regMu);
    g_held.erase(v);
}

// Movie affinity (uiframe::Current): the movie an ObjectInterface belongs to (null: not known).
static void* OwnerOf(void* oi) {
    std::lock_guard lk(g_regMu);
    auto it = g_oiMovie.find(oi);
    return it == g_oiMovie.end() ? nullptr : it->second;
}

// True (and logged) when the object belongs to a movie other than the one running on this thread. The game may run
// that movie's AS3 on another thread right now (the main thread's QDF_* calls before a level load): touching its
// reference counts from here raced the game and corrupted the AS3 GC (load crash exe+0x10543a0, session 10).
static bool Foreign(void* oi, const char* op) {
    if (!oi) return false;
    void* owner = OwnerOf(oi);
    void* cur = uiframe::Current();
    if (!owner || owner == cur) return false;
    static std::atomic<int> n{0};
    if (n++ < 40) {
        LOG("gfx: %s on an object of movie %p from movie %p's context - refused", op, owner, cur);
        if (n <= 5) crash::LogBacktrace("gfx: foreign access");
    }
    return true;
}

// Held values handed back while another movie runs: released in their own movie's next frame (FlushDeferred from
// the Advance hook) or by its destructor (ReleaseForMovie).
std::unordered_map<void*, std::vector<std::unique_ptr<Value>>> g_deferred;  // g_regMu

void ReleaseForMovie(void* movie) {
    std::vector<Value*> drop;
    {
        std::lock_guard lk(g_regMu);
        for (Value* v : g_held) {
            auto it = g_oiMovie.find(v->pObjectInterface);
            if (it != g_oiMovie.end() && it->second == movie) drop.push_back(v);
        }
        for (Value* v : drop) g_held.erase(v);
        for (auto it = g_oiMovie.begin(); it != g_oiMovie.end();)
            it = it->second == movie ? g_oiMovie.erase(it) : std::next(it);
    }
    for (Value* v : drop) {
        ReleaseRaw(v->pObjectInterface, v, v->data);
        v->pObjectInterface = nullptr;
        v->type = 0;
        v->data = nullptr;
    }
    if (!drop.empty()) LOG("gfx: released %zu held values of movie %p before its destruction", drop.size(), movie);
    std::vector<std::unique_ptr<Value>> parked;
    {
        std::lock_guard lk(g_regMu);
        auto it = g_deferred.find(movie);
        if (it != g_deferred.end()) {
            parked.swap(it->second);
            g_deferred.erase(it);
        }
    }
    parked.clear();  // released above (held values of this movie): deleting them releases nothing
}

void Drop(std::unique_ptr<Value> v) {
    if (!v) return;
    void* owner = (v->type & 0x40) && v->pObjectInterface ? OwnerOf(v->pObjectInterface) : nullptr;
    if (!owner || owner == uiframe::Current()) {
        v.reset();
        return;
    }
    std::lock_guard lk(g_regMu);
    g_deferred[owner].push_back(std::move(v));
}

void FlushDeferred(void* movie) {
    std::vector<std::unique_ptr<Value>> parked;
    {
        std::lock_guard lk(g_regMu);
        auto it = g_deferred.find(movie);
        if (it == g_deferred.end()) return;
        parked.swap(it->second);
        g_deferred.erase(it);
    }
    parked.clear();  // this movie is running on this thread now (Advance hook)
}

void InstallCrashReport() { crash::OnGcCrash(LogActivity); }

void Bury(std::unique_ptr<Value> v) {
    static std::mutex mu;
    static std::deque<std::pair<DWORD, std::unique_ptr<Value>>> grave;
    if (!v) return;
    v->Forget();
    std::lock_guard lk(mu);
    DWORD now = GetTickCount();
    while (!grave.empty() && now - grave.front().first > 60000) grave.pop_front();
    grave.emplace_back(now, std::move(v));
}

void Value::Release() {
    if (!((type & 0x40) && pObjectInterface)) {  // unmanaged, or already released by its movie's destructor
        pObjectInterface = nullptr;
        type = 0;
        data = nullptr;
        return;
    }
    // Reference counts feed the movie's GC: only under the movie lock. Mod code on the UI thread already holds it;
    // another thread waits for a destructor running elsewhere (which releases a held value of its own movie first).
    std::unique_lock mk(uiframe::Lock(), std::chrono::milliseconds(2000));
    if (!mk.owns_lock()) {
        static int n = 0;
        if (n++ < 10) LOG("gfx: Release without the movie lock; value %p leaked (still linked)", (void*)this);
        return;  // fields untouched: the node stays valid for its movie
    }
    // A held value must be handed back with Drop when it may belong to another movie; a foreign Release here is a
    // bug in the caller (logged), done anyway: its storage is going away and must not stay linked.
    Foreign(pObjectInterface, "Release");
    Unregister(this);
    if ((type & 0x40) && pObjectInterface) ReleaseRaw(pObjectInterface, this, data);  // ReleaseForMovie may have run
    pObjectInterface = nullptr;
    type = 0;
    data = nullptr;
}

static const char* StringPtr(const Value& v) {
    __try {
        return (v.type & 0x40) ? (v.ms ? *v.ms : nullptr) : v.s;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

static void AddRefRaw(void* oi, Value* v, void* data) {
    CheckThread("AddRef");
    Note("addref", data);
    uint32_t before = 0;
    bool watch = RcWatch() && (v->type & 0x0f) >= 8 && ReadRc(data, &before);  // objects only (strings: no GC node)
    __try {
        reinterpret_cast<ReleaseFn>((*reinterpret_cast<void***>(oi))[1])(oi, v, data);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (watch) CheckRc("addref", data, before, +1);
}

void Value::CopyFrom(const Value& o) {
    Release();
    type = o.type;
    aux = o.aux;
    data = o.data;
    pObjectInterface = o.pObjectInterface;
    if ((type & 0x40) && pObjectInterface && Foreign(pObjectInterface, "AddRef")) {
        pObjectInterface = nullptr;  // hold nothing (never linked)
        type = 0;
        data = nullptr;
        return;
    }
    if ((type & 0x40) && pObjectInterface) {
        std::unique_lock mk(uiframe::Lock(), std::chrono::milliseconds(200));
        if (mk.owns_lock()) {
            AddRefRaw(pObjectInterface, this, data);
            std::lock_guard lk(g_regMu);
            g_held.insert(this);
        } else {
            pObjectInterface = nullptr;  // a movie is being destroyed: hold nothing (never linked)
            type = 0;
            data = nullptr;
        }
    }
}

std::string ToString(const Value& v) {
    switch (KindOf(v)) {
        case kString: {
            const char* s = StringPtr(v);
            return s ? s : "";
        }
        case kInt: return std::to_string(v.i);
        case kUInt: return std::to_string(v.u);
        case kNumber: {
            char b[32];
            snprintf(b, sizeof b, "%g", v.d);
            return b;
        }
        case kBool: return v.b ? "true" : "false";
        default: return {};
    }
}

bool ToBool(const Value& v, bool dflt) {
    switch (KindOf(v)) {
        case kBool: return v.b;
        case kInt: return v.i != 0;
        case kUInt: return v.u != 0;
        case kNumber: return v.d != 0;
        default: return dflt;
    }
}

double ToNumber(const Value& v, double dflt) {
    switch (KindOf(v)) {
        case kInt: return v.i;
        case kUInt: return v.u;
        case kNumber: return v.d;
        case kBool: return v.b ? 1 : 0;
        default: return dflt;
    }
}

static bool GetMemberRaw(void* oi, void* pdata, const char* name, Value* out, bool dobj) {
    CheckThread("GetMember");
    __try {
        return Slot<GetMemberFn>(oi, 0x20)(oi, pdata, name, out, dobj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static bool InvokeRaw(void* oi, void* pdata, Value* result, const char* name, const Value* args, size_t n,
                      bool dobj) {
    CheckThread("Invoke");
    __try {
        return Slot<InvokeFn>(oi, 0x30)(oi, pdata, result, name, args, n, dobj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool GetMember(const Value& obj, const char* name, Value* out) {
    if (!IsObject(obj) || Foreign(obj.pObjectInterface, "GetMember")) return false;
    bool ok = GetMemberRaw(obj.pObjectInterface, obj.data, name, out, IsDObj(obj));
    if (!ok && KindOf(*out) != kUndefined) out->Release();
    return ok;
}

bool Invoke(const Value& obj, const char* name, Value* result, const Value* args, size_t nargs) {
    if (!IsObject(obj) || Foreign(obj.pObjectInterface, "Invoke")) return false;
    return InvokeRaw(obj.pObjectInterface, obj.data, result, name, args, nargs, IsDObj(obj));
}

bool SetMember(const Value& obj, const char* name, const Value& v) {
    if (!IsObject(obj) || Foreign(obj.pObjectInterface, "SetMember")) return false;
    CheckThread("SetMember");
    using SetMemberFn = bool(__fastcall*)(void* oi, void* pdata, const char* name, const Value& v, bool isdobj);
    __try {
        return Slot<SetMemberFn>(obj.pObjectInterface, 0x28)(obj.pObjectInterface, obj.data, name, v, IsDObj(obj));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static bool CreateObjectRaw(void* root, Value* out, const char* cls, const Value* args, size_t n) {
    using CreateFn = void(__fastcall*)(void* root, Value* out, const char* cls, const Value* args, unsigned n);
    __try {
        reinterpret_cast<CreateFn>((*reinterpret_cast<void***>(root))[47])(root, out, cls, args, unsigned(n));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CreateObject(void* movie, const char* className, Value* out, const Value* args, size_t nargs) {
    if (!movie || movie != uiframe::Current()) {
        LOG("gfx: CreateObject(%s) outside its movie's context - refused", className);
        return false;
    }
    CheckThread("CreateObject");
    void* root = nullptr;
    __try {
        root = *reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + 0x18);
        if (!root || *reinterpret_cast<uintptr_t*>(root) != reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + 0x19fc9c0)
            root = nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        root = nullptr;
    }
    if (!root) {
        LOG("gfx: CreateObject(%s): movie %p has no AS3 movie root", className, movie);
        return false;
    }
    Note("create", movie);
    if (!CreateObjectRaw(root, out, className, args, nargs)) return false;
    if (KindOf(*out) < kObject || !out->data) {
        LOG("gfx: CreateObject(%s) made no object (type %#x)", className, out->type);
        return false;
    }
    NoteMovie(out->pObjectInterface, movie);
    return true;
}

namespace {
struct Visitor;
using VisitCb = const std::function<void(const char*, const Value&)>*;
struct Visitor {
    void** vtable;
    VisitCb cb;
};
void __fastcall V_Dtor(Visitor*, unsigned) {}
bool __fastcall V_IncludeAS3(Visitor*) { return true; }
void __fastcall V_Visit(Visitor* v, const char* name, const Value* val) {
    try {
        (*v->cb)(name, *val);
    } catch (...) {
    }
}
void* g_visitorVt[3] = {(void*)V_Dtor, (void*)V_IncludeAS3, (void*)V_Visit};
using VisitMembersFn = void(__fastcall*)(void* oi, void* pdata, Visitor* v, bool isdobj);

void VisitRaw(void* oi, void* pdata, Visitor* v, bool dobj) {
    CheckThread("VisitMembers");
    __try {
        Slot<VisitMembersFn>(oi, 0x50)(oi, pdata, v, dobj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
}  // namespace

void VisitMembers(const Value& obj, const std::function<void(const char*, const Value&)>& fn) {
    if (!IsObject(obj) || Foreign(obj.pObjectInterface, "VisitMembers")) return;
    Visitor v{g_visitorVt, &fn};
    VisitRaw(obj.pObjectInterface, obj.data, &v, IsDObj(obj));
}

std::string Describe(const Value& v, int depth) {
    switch (KindOf(v)) {
        case kUndefined: return "undefined";
        case kNull: return "null";
        case kString: return "'" + ToString(v) + "'";
        case kObject: case kArray: case kDisplayObject: {
            if (depth <= 0) return "{...}";
            std::string out = "{";
            int n = 0;
            VisitMembers(v, [&](const char* name, const Value& m) {
                if (n++ > 40) return;
                if (out.size() > 1) out += " ";
                out += name ? name : "?";
                out += "=";
                out += Describe(m, depth - 1);
            });
            return out + "}";
        }
        default: return ToString(v);
    }
}

std::string GetString(const Value& obj, const char* name) {
    Value v;
    if (!GetMember(obj, name, &v)) return {};
    return ToString(v);
}

bool GetBool(const Value& obj, const char* name, bool dflt) {
    Value v;
    if (!GetMember(obj, name, &v)) return dflt;
    return ToBool(v, dflt);
}

double GetNumber(const Value& obj, const char* name, double dflt) {
    Value v;
    if (!GetMember(obj, name, &v)) return dflt;
    return ToNumber(v, dflt);
}

bool IsShown(const Value& obj) {
    // Values are linked into the movie's managed-value list (pNext/pPrev): never copy or move them; alternate two.
    Value slots[2];
    const Value* node = &obj;
    for (int i = 0; i < 40; ++i) {
        if (!GetBool(*node, "visible", true) || GetNumber(*node, "alpha", 1.0) <= 0.01) return false;
        Value& next = slots[i & 1];
        next.Release();
        if (!GetMember(*node, "parent", &next) || !IsObject(next)) {
            Value stage;
            return GetMember(*node, "stage", &stage) && IsObject(stage);
        }
        node = &next;
    }
    return true;
}

bool IsMenuComponent(const Value& obj) {
    Value v;
    return GetMember(obj, "focused", &v) && KindOf(v) == kBool;
}

namespace {

// A TextField is recognised by having a string "text" member; containers have numChildren. Invisible
// (visible == false) or fully transparent (alpha == 0) subtrees are skipped. visit returns false to skip a subtree.
template <class Visit>
void Walk(const Value& node, int depth, double alpha, const WalkOptions& opt, int& budget, Visit&& visit) {
    if (--budget < 0 || depth > opt.maxDepth) return;
    if ((depth > 0 || !opt.ignoreRootVisibility) && !opt.includeHidden) {
        if (!GetBool(node, "visible", true)) return;
        alpha *= GetNumber(node, "alpha", 1.0);
        if (alpha <= 0.01) return;
    }
    Value t;
    if (GetMember(node, "text", &t) && KindOf(t) == kString) {
        if (alpha >= opt.minAlpha) visit(node, depth, &t);
        return;
    }
    if (!visit(node, depth, nullptr)) return;
    int n = int(GetNumber(node, "numChildren", 0));
    if (n <= 0 || n > 500) return;
    for (int i = 0; i < n && budget >= 0; ++i) {
        Value idx(i), child;
        if (!Invoke(node, "getChildAt", &child, &idx, 1) || !IsObject(child)) continue;
        Walk(child, depth + 1, alpha, opt, budget, visit);
    }
}

}  // namespace

std::vector<std::string> CollectTexts(const Value& root, const WalkOptions& opt) {
    std::vector<std::string> out;
    int budget = 600;
    Walk(root, 0, 1.0, opt, budget, [&](const Value& node, int depth, const Value* text) {
        if (!text) return !(opt.skipComponents && depth > 0 && IsMenuComponent(node));
        std::string s = Trim(ToString(*text));
        if (s.empty()) return true;
        if (!out.empty() && out.back() == s) return true;
        out.push_back(std::move(s));
        return true;
    });
    return out;
}

std::vector<TextItem> CollectTextItems(const Value& root, int maxDepth) {
    std::vector<TextItem> out;
    int budget = 1500;
    struct Rec {
        static void Go(const Value& node, int depth, double alpha, bool vis, int maxDepth, int& budget,
                       std::vector<TextItem>& out) {
            if (--budget < 0 || depth > maxDepth) return;
            if (depth > 0) {
                vis = vis && GetBool(node, "visible", true);
                alpha *= GetNumber(node, "alpha", 1.0);
            }
            Value t;
            if (GetMember(node, "text", &t) && KindOf(t) == kString) {
                std::string s = Trim(ToString(t));
                if (!s.empty()) out.push_back({std::move(s), depth, alpha, vis});
                return;
            }
            int n = int(GetNumber(node, "numChildren", 0));
            if (n <= 0 || n > 500) return;
            for (int i = 0; i < n && budget >= 0; ++i) {
                Value idx(i), child;
                if (!Invoke(node, "getChildAt", &child, &idx, 1) || !IsObject(child)) continue;
                Go(child, depth + 1, alpha, vis, maxDepth, budget, out);
            }
        }
    };
    Rec::Go(root, 0, 1.0, true, maxDepth, budget, out);
    return out;
}

void DumpTree(const Value& root, int maxDepth) {
    int budget = 2000;
    WalkOptions opt;
    opt.maxDepth = maxDepth;
    opt.ignoreRootVisibility = true;
    opt.minAlpha = 0;
    opt.includeHidden = true;
    Walk(root, 0, 1.0, opt, budget, [&](const Value& node, int depth, const Value* text) {
        std::string name = GetString(node, "name");
        std::string indent(size_t(depth) * 2, ' ');
        double a = GetNumber(node, "alpha", 1.0);
        if (text)
            LOG("tree %s%s a=%.2f v=%d text '%s'", indent.c_str(), name.c_str(), a, int(GetBool(node, "visible", true)),
                ToString(*text).c_str());
        else if (depth <= 1)
            LOG("tree %s%s a=%.2f v=%d (%d children)%s", indent.c_str(), name.c_str(), a,
                int(GetBool(node, "visible", true)), int(GetNumber(node, "numChildren", 0)),
                IsMenuComponent(node) ? " [component]" : "");
        return true;
    });
}

}  // namespace dbha::gfx
