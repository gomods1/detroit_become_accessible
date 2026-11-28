#include "game/loc.h"

#include <windows.h>

#include <map>
#include <mutex>
#include <set>
#include <vector>

#include "core/log.h"
#include "core/text.h"
#include "game/as3bridge.h"
#include "game/gfx.h"
#include "game/uiframe.h"

namespace dbha::loc {
namespace {

std::mutex g_mu;
std::map<std::string, std::string> g_cache;  // key -> text ("" = the game does not know it)
std::set<std::string> g_queue;
std::string g_lang;
int g_form = -1;  // which argument form the game's translator accepts: 0 "KEY", 1 "$KEY" (probed once)

bool Call(const gfx::Value& self, const std::string& arg, std::string& out) {
    gfx::Value a;
    a.type = gfx::kString;
    a.s = arg.c_str();
    gfx::Value r;
    bool ok = gfx::Invoke(self, "QDF_Translate", &r, &a, 1);
    a.type = 0;  // unmanaged argument: nothing to release
    a.s = nullptr;
    if (!ok) return false;
    out = text::Clean(gfx::ToString(r));
    return true;
}

// Resolves queued keys with the `this` of the AS3 call being reported (alive while it runs). No Value is held
// across calls: movies are destroyed on another thread during loads (holding one crashed the game silently).
void Resolve(const gfx::Value& self);

void Pump(void*, const gfx::Value* a, unsigned n) {
    if (n < 1 || !gfx::IsObject(a[0])) return;
    Resolve(a[0]);
}

// Quiet gameplay has no AS3 calls: the subtitles movie (GLOBAL_SUBTITLES_01) lives from the main menu on (same
// address in menus and levels, 2026-11-27); its `this` is held and used only from its own Advance callback. If it
// is ever destroyed the Value is abandoned (never released or freed: it is linked into the dead movie's list).
gfx::Value* g_held = nullptr;
void* g_heldMovie = nullptr;
uint32_t g_heldGen = 0;

void Hold(void* movie, const gfx::Value* a, unsigned n) {
    if (g_held || n < 2 || !gfx::IsObject(a[0])) return;
    if (gfx::ToString(a[1]).rfind("GLOBAL_SUBTITLES_01.", 0) != 0) return;
    g_held = new gfx::Value();
    g_held->CopyFrom(a[0]);
    g_heldMovie = movie;
    g_heldGen = uiframe::Generation(movie);
    LOG("loc: holding the subtitles movie %p", movie);
}

void Frame(void* movie) {
    if (!g_held || movie != g_heldMovie) return;
    if (uiframe::Generation(movie) != g_heldGen) {
        LOG("loc: subtitles movie destroyed; dropping its value");
        delete g_held;  // already released by the destructor hook (gfx::ReleaseForMovie)
        g_held = nullptr;
        return;
    }
    Resolve(*g_held);
}

void Resolve(const gfx::Value& self) {
    const gfx::Value* a = &self;
    std::vector<std::string> todo;
    {
        std::lock_guard lk(g_mu);
        if (g_queue.empty()) return;
        if (g_lang != text::Language()) {
            g_lang = text::Language();
            g_cache.clear();
        }
        for (auto it = g_queue.begin(); it != g_queue.end() && todo.size() < 8;) {
            todo.push_back(*it);
            it = g_queue.erase(it);
        }
    }
    for (auto& key : todo) {
        std::string out;
        bool failed = false;
        for (int form = 0; form < 2; ++form) {
            if (g_form >= 0 && form != g_form) continue;
            std::string arg = form ? "$" + key : key;
            std::string t;
            if (!Call(*a, arg, t)) {
                failed = true;
                break;
            }
            if (!t.empty() && t != arg && t != key) {
                out = t;
                if (g_form < 0) {
                    g_form = form;
                    LOG("loc: QDF_Translate takes form %d ('%s' -> '%s')", form, arg.c_str(), t.c_str());
                }
                break;
            }
        }
        std::lock_guard lk(g_mu);
        if (failed) g_queue.insert(key);
        // "" = unknown to the game. The game's lookup answers "[LOCALIZATION_ERROR]" for some system keys
        // (06MA, 2026-11-28: X0000X_SYSTEM_CHOICEGROUP_PC_CHOICE_TALKTO, drawn as HABLAR): unknown too, so callers
        // fall back to the drawn text.
        else g_cache[key] = out.rfind("[LOCALIZATION", 0) == 0 ? std::string() : out;
    }
}

}  // namespace

std::string Translate(const std::string& raw) {
    std::string key = !raw.empty() && raw[0] == '$' ? raw.substr(1) : raw;
    if (key.empty()) return {};
    std::lock_guard lk(g_mu);
    if (g_lang != text::Language()) {
        g_lang = text::Language();
        g_cache.clear();
    }
    auto it = g_cache.find(key);
    if (it != g_cache.end()) return it->second;
    g_queue.insert(key);
    return {};
}

void Prefetch(const std::string& key) { Translate(key); }

void Init() {
    // Any AS3 call the bridge reports will do; prompt updates arrive every frame while a prompt is drawn.
    for (const char* cb : {"DBHA_trace", "DBHA_iupdate", "DBHA_ishow", "DBHA_iinit", "DBHA_focus"}) as3::On(cb, Pump);
    as3::On("DBHA_trace", Hold);
    uiframe::On(Frame);
}

}  // namespace dbha::loc
