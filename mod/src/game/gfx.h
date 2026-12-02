#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Scaleform GFx (4.x) value as laid out in this build (verified 2026-11-24 from ExternalInterface args, see
// PATCH_TARGETS.md): 0x30 bytes.
namespace dbha::gfx {

struct Value {
    void* pNext = nullptr;             // +0x00 managed-value list
    void* pPrev = nullptr;             // +0x08
    void* pObjectInterface = nullptr;  // +0x10
    uint32_t type = 0;                 // +0x18  low bits: 0 undefined, 1 null, 2 bool, 3 int, 4 uint, 5 number,
                                       //        6 string, 8 object, 9 array, 10 display object; 0x40 = managed
    uint32_t pad = 0;
    union {                            // +0x20
        bool b;
        int32_t i;
        uint32_t u;
        double d;
        const char* s;                 // unmanaged string
        const char** ms;               // managed string: pointer to node whose first field is the char*
        void* data = nullptr;
    };
    uint64_t aux = 0;                  // +0x28

    Value() = default;
    explicit Value(int v) : type(3) { i = v; }
    Value(const Value&) = delete;      // managed values are refcounted by the ObjectInterface; never copy
    Value& operator=(const Value&) = delete;
    ~Value() { Release(); }
    void Release();                    // drops the reference of a managed value (ObjectInterface slot +0x10)
    // Takes a reference to o (ObjectInterface slot +0x08 links this Value into the movie's list, so a held Value
    // must not move: keep held Values on the heap) and hold them only briefly (a movie may be unloaded).
    void CopyFrom(const Value& o);
    // Drops a Value that was never linked into a movie (or was already released by ReleaseForMovie). A linked value
    // must go through Release() so the node stays valid for its movie.
    void Forget() { Release(); }
    // Plain (unmanaged) values to pass as arguments; the string is copied by the callee, keep it alive until then.
    void SetString(const char* str) { Release(); type = 6; s = str; }
    void SetNumber(double v) { Release(); type = 5; d = v; }
    void SetInt(int v) { Release(); type = 3; i = v; }
    void SetBool(bool v) { Release(); type = 2; data = nullptr; b = v; }
};
static_assert(sizeof(Value) == 0x30, "GFx::Value size");

// Disposal of a held Value whose movie is being destroyed: its memory is kept for a minute instead of freed (belt
// and braces: ReleaseForMovie has already unlinked it from the movie's external-value list).
void Bury(std::unique_ptr<Value> v);
// Registry of held values (see gfx.cpp): the AS3 bridge tells which movie a value's ObjectInterface belongs to;
// the movie destructor hook releases the mod's values of that movie before the destructor runs (lock held).
void NoteMovie(void* oi, void* movie);
// Crash forensics: records an event (static string) in the ring logged when the AS3 collector faults.
void Note(const char* op, const void* p);
void InstallCrashReport();  // registers that log with core/crash
void ReleaseForMovie(void* movie);
// Hands back a held value that may belong to another movie than the one running now (movie affinity, see
// uiframe::Current): released at once if it is this movie's, else in its own movie's next frame or destructor.
void Drop(std::unique_ptr<Value> v);
void FlushDeferred(void* movie);  // uiframe's Advance hook: release values parked for this movie

enum Kind { kUndefined = 0, kNull = 1, kBool = 2, kInt = 3, kUInt = 4, kNumber = 5, kString = 6, kObject = 8,
            kArray = 9, kDisplayObject = 10 };
inline int KindOf(const Value& v) { return int(v.type & 0x8f); }
inline bool IsObject(const Value& v) { int k = KindOf(v); return k >= 8 && k <= 11 && v.pObjectInterface && v.data; }
std::string ToString(const Value& v);  // strings and numbers; empty otherwise
bool ToBool(const Value& v, bool dflt);
double ToNumber(const Value& v, double dflt);

// ObjectInterface calls (AS3 implementation, vtable exe+0x19ff1d8; slots verified by decompilation 2026-11-25).
// All are guarded with SEH: a failure returns false and leaves *out undefined.
bool GetMember(const Value& obj, const char* name, Value* out);
bool Invoke(const Value& obj, const char* name, Value* result, const Value* args = nullptr, size_t nargs = 0);
bool SetMember(const Value& obj, const char* name, const Value& v);
// new <className>(args...) in the movie running on this thread (uiframe::Current). AS3 MovieRoot::CreateObject
// FUN_14103cfe0 ("Exception in CreateObject"): slot 47 of the root's vtable exe+0x19fc9c0, the root at MovieImpl+0x18
// (seen in the running game 2026-12-02; the vtable is checked before the call). className is "package.Class".
// False (and *out undefined) when the movie is not the current one, the root is not the AS3 one, or AS3 threw.
bool CreateObject(void* movie, const char* className, Value* out, const Value* args = nullptr, size_t nargs = 0);

// Dynamic members of an object (e.g. the {…} the engine passes to QDF_ functions). Slot +0x50; the visitor gets a
// temporary Value: read it inside the callback only.
void VisitMembers(const Value& obj, const std::function<void(const char* name, const Value& v)>& fn);
// "{a=1 b='x' c={…}}" for logs (one level of nesting).
std::string Describe(const Value& v, int depth = 1);

// Convenience readers.
std::string GetString(const Value& obj, const char* name);
bool GetBool(const Value& obj, const char* name, bool dflt);
double GetNumber(const Value& obj, const char* name, double dflt);

// Every visible TextField's text under a display object, in display-list order (depth first), trimmed, empty and
// consecutive duplicates dropped (QDText draws the same string twice: front and back field).
struct WalkOptions {
    int maxDepth = 10;
    bool ignoreRootVisibility = false;  // QDF_show runs while the screen is still hidden
    bool skipComponents = false;        // skip focusable menu components (they speak on focus)
    bool includeHidden = false;         // discovery dumps: also walk invisible subtrees
    double minAlpha = 0.3;              // text drawn fainter than this is decoration (MenuComponent "zigouigouis")
};
std::vector<std::string> CollectTexts(const Value& root, const WalkOptions& opt = {});
// Texts with where they were found, for component-specific readers.
struct TextItem {
    std::string text;
    int depth;     // 1 = the root's child
    double alpha;  // effective (product of the ancestors' alpha, root excluded)
    bool visible;  // every ancestor below the root visible
};
std::vector<TextItem> CollectTextItems(const Value& root, int maxDepth = 10);
// True if obj and every ancestor up to the stage are visible and not transparent, and it is on a stage.
bool IsShown(const Value& obj);
// A QD menu component (MenuComponent and subclasses): has a public Boolean getter "focused".
bool IsMenuComponent(const Value& obj);
// Discovery aid: log the display tree (name, class-ish members, text) under root.
void DumpTree(const Value& root, int maxDepth = 6);

}  // namespace dbha::gfx
