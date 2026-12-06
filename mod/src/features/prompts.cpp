// Interaction / QTE prompts: Scaleform movie GLOBAL_ACTION_01, one movie instance per prompt. The engine calls
// (verified in the prologue, 2026-11-25):
//   QDF_initInteraction({txt='$GUI_ACTION_KNEELDOWN', iDeviceType, iDeviceId, iBehavior, iActionType,
//                        moveVectorAngle, angleStickRotation, iGameplayType, type, labelSide})
//   QDF_onShowInteraction -> visible;  QDF_update({fDistance, fPosX, fPosY}) every frame while visible;
//   QDF_onStart (player began), QDF_KE_onWin / QDF_KE_onLose, QDF_KE_onHide, QDF_OnRelease.
// Constants: extract/as3/GLOBAL_ACTION_01/.../InteractData.as.
#include "features/prompts.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <thread>
#include <cstring>
#include <deque>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core/hooks.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "game/as3bridge.h"
#include "game/gfx.h"
#include "game/loc.h"
#include "game/uiframe.h"
#include "game/world.h"
#include "features/analysis.h"
#include "features/autowalk.h"
#include "features/gesture.h"
#include "features/facing.h"
#include "features/reconstruct.h"
#include "features/rooms.h"
#include "features/scanner.h"
#include "features/screens.h"

namespace dbha::prompts {
namespace {

enum { kTypeNormal = 0, kTypeFight = 1, kTypeTuto = 2 };
enum { kBehClassic = 0, kBehMash = 1, kBehHold = 2, kBehOverdrive = 3 };
enum { kDevButton = 0, kDevStick = 1, kDevGyro = 2, kDevTouchpad = 3, kDevKeyboard = 4, kDevXboxButton = 5 };
enum { kActVector = 0, kActRotation = 1 };
enum { kGameplayHokami = 1, kGameplayStickWiggle = 3, kGameplayParkour = 4 };  // 4: observed on every 06MB jump

struct Prompt {
    std::string key;    // txt, e.g. "$GUI_ACTION_KNEELDOWN"
    int type = 0, behavior = 0, device = 0, deviceId = 0, action = 0, gameplay = 0;
    double angle = 0, rotation = 0, start = 0;
    bool visible = false;
    double distance = -1, posX = 0, posY = 0;
    std::string spoken;  // what was said for it (label + input)
    std::string keyLabel;  // drawn key name for key prompts ("E", "1")
    std::string label;     // the drawn action label ("" for bare "mantén E")
    std::string target;    // the named point it acts on, as spoken in brackets ("Bedroom Magazines"), "" none
    bool chained = false;  // its label was inherited from the action just completed
    int keyCode = 0;       // the player's binding for a pad button (QDKeyCode: 1.. mouse, 2001.. keyboard), 0 unknown
    DWORD shownAt = 0;
    double progress = 0, timer = 0;
    bool done = false;     // won, lost or hidden since the gesture started
    bool ended = false;    // won or lost
    DWORD hiddenAt = 0;    // last hide (the game hides and re-shows prompts; a short hide is not an end)
};

std::mutex g_mu;  // g_prompts is read by the mod thread (hotkeys) too
std::map<void*, Prompt> g_prompts;
// A pure look-at hint ("hold Q to look", Hokami gameplay without an action label). Hokami prompts that carry an
// action ("ANALIZAR, hold Q" on a clue close-up, 2026-11-27) are real actions: their progress fills at once and they
// must be held until they win.
bool IsLookHint(const Prompt& p) { return p.gameplay == kGameplayHokami && (p.key.empty() || p.key == "$"); }
void* g_selected = nullptr;  // prompt chosen with F4 (Enter performs it while it is visible)
DWORD g_selectedAt = 0;
// The last prompt announced (not a look hint) and when: Enter right after hearing it performs it, even when an older
// walk target is still pending (03C: "LEER (Magazine)" announced at Fowler's door; Enter searched the door again).
void* g_announced = nullptr;
DWORD g_announcedAt = 0;
// Its text and key: the prompt slot is released soon after it hides (05K: "COGER (Reset Plate)" hidden and gone
// 1 s after it was said).
std::string g_announcedSpoken, g_announcedKey;
// It was performed (won or lost) since: a hidden prompt that already did its job is never searched for again (05K,
// 2026-11-29: Enter right after a door opened searched around that door and wedged Kara in its frame).
bool g_announcedEnded = false;
// Door prompts announced lately: (target without spaces, when). Their name family is the current phase's doors
// (rooms::Family, OpenDoorLocked). g_mu.
std::vector<std::pair<std::string, DWORD>> g_doorTargets;
bool DoorKey(const std::string& k);
constexpr DWORD kAnnouncedMs = 8000;
// When Enter last performed a look-at hint. 05K (2026-11-29): "hold Q to look" is redrawn wherever Kara stops; Enter
// took it instead of the plate / tray she had walked to, again and again. A look done lately is not taken again in
// place of the chosen target, and looking keeps that target for the next Enter.
DWORD g_lookDoneAt = 0;
constexpr DWORD kLookAgainMs = 60000;
// The chosen action itself: the game recycles prompt movies and re-shows an action in another slot (a prompt hides
// when a neighbour appears and comes back), so the selection follows the label + target, not the slot.
std::string g_selectedSpoken, g_selectedKey;

// Learned label texts (key without '$' -> drawn text) and the scanner focus.
std::mutex g_labelMu;
std::map<std::string, std::string> g_labels;
bool g_labelsLoaded = false;
std::string g_focusKey, g_focusName;
world::Vec3 g_focusPos;
world::Vec3 g_focusApproach;  // where to stand for its prompt (SetApproach)
DWORD g_steerStoppedFor = 0;  // shownAt of the traversal prompt a straight-line steer stopped at
DWORD g_focusWalkStopped = 0;  // g_focusAt of the focus whose walk was stopped at its prompt
bool g_hasApproach = false;
bool g_focusIsPlace = true;  // the focus is a point of interest (else an object or a person)
DWORD g_focusAt = 0;

std::wstring LabelsPath() { return log::Dir() + L"labels_" + log::Wide(text::Language()) + L".txt"; }

void LoadLabels() {  // g_labelMu held
    if (g_labelsLoaded) return;
    g_labelsLoaded = true;
    FILE* f = _wfopen(LabelsPath().c_str(), L"rb");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        std::string l = line;
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        size_t eq = l.find('=');
        if (eq != std::string::npos) g_labels[l.substr(0, eq)] = l.substr(eq + 1);
    }
    fclose(f);
}

void LearnLabel(const std::string& rawKey, const std::string& label) {
    std::string key = rawKey.size() > 1 && rawKey[0] == '$' ? rawKey.substr(1) : rawKey;
    if (key.empty() || label.empty() || label.find('=') != std::string::npos) return;
    std::lock_guard lk(g_labelMu);
    LoadLabels();
    auto it = g_labels.find(key);
    if (it != g_labels.end() && it->second == label) return;
    g_labels[key] = label;
    FILE* f = _wfopen(LabelsPath().c_str(), L"wb");
    if (!f) return;
    for (auto& [k, v] : g_labels) fprintf(f, "%s=%s\n", k.c_str(), v.c_str());
    fclose(f);
}

// Prompts waiting one frame after QDF_onShowInteraction, so the label text is drawn (and translated).
struct PendingShow {
    std::unique_ptr<gfx::Value> obj;
    void* movie = nullptr;
    DWORD since = 0;
    int reads = 0;
    std::string lastLabel;
    uint32_t gen = 0;
    PendingShow() = default;
    PendingShow(PendingShow&&) = default;
    PendingShow& operator=(PendingShow&& o) {
        Drop();
        obj = std::move(o.obj);
        movie = o.movie;
        since = o.since;
        reads = o.reads;
        lastLabel = std::move(o.lastLabel);
        gen = o.gen;
        return *this;
    }
    bool Stale() const { return obj && uiframe::Generation(movie) != gen; }
    void Drop() {
        if (Stale()) gfx::Bury(std::move(obj));
        gfx::Drop(std::move(obj));  // movie affinity: released in its own movie's context
    }
    ~PendingShow() { Drop(); }
};
std::vector<PendingShow> g_pending;
constexpr int kSearchSides = 4;
struct Search {
    bool active = false;
    int attempt = 0;     // -1 = turn only, 0 = straight to the target, 1..kSearchSides = around it
    int phase = 0;       // 0 walking, 1 facing, 2 settling
    DWORD since = 0;
    world::Vec3 from;    // where the player stood when the search began (sides are relative to it)
    bool door = false;   // the current focus is a door opened on the way to `resume`
    // A cinematic sequence named after the searched place started during the search (OnSequence): the place's own
    // scene. The search does not go round to the next side after that.
    std::string scene;
    DWORD sceneAt = 0;
} g_search;
// The walk or search a door interrupted: walked / searched again once the door is open.
struct Resume {
    std::string key, name;
    world::Vec3 pos;
    DWORD at = 0;          // when to resume (0 = nothing to resume)
    bool walkOnly = false; // a plain walk (B): walk on to walkPos, do not perform anything there
    float arrive = 2.5f;
    world::Vec3 walkPos;
    std::string walkName;
} g_resume;
// Doors already opened on the way to the current destination (a route can need several; none is tried twice).
struct Route {
    world::Vec3 target;
    DWORD at = 0;
    std::vector<world::Vec3> doors;
    int nearDoors = 0;  // NearDoorLocked steps on this route (05K: two unreachable doors alternated forever)
    bool quickResumed = false;  // went on once from a door with no prompt (doors that open by themselves)
    bool gaveUpResumed = false;  // went on once after a door search found nothing
} g_route;
constexpr size_t kMaxRouteDoors = 3;
// Prompts drawn recently, with their engine action's position: the Actions view lists them while they are off
// screen (the game draws a prompt only while its thing is in view; the look-around sweep fills this list).
struct Seen {
    std::string key, label, name;
    world::Vec3 pos;
    DWORD at = 0;
};
std::vector<Seen> g_seen;
std::atomic<bool> g_sweeping{false};
void Sweep();
double g_angleOverride = -1;  // arrow keys: the direction the player chose (degrees), -1 = the prompt's
std::deque<void*> g_autoPerform;  // prompts to perform at the next Ticks (composite actions, leaving views)
// Prompts whose hold gesture is running (never performed twice at once), with its start; holds last <= 30 s.
std::map<void*, DWORD> g_holdingAt;
bool Holding(void* m) {
    auto it = g_holdingAt.find(m);
    return it != g_holdingAt.end() && GetTickCount() - it->second < 32000;
}

int GetInt(const gfx::Value& o, const char* name, int dflt = 0) { return int(gfx::GetNumber(o, name, dflt)); }

std::string DirName(double angleDeg) {
    // 0 = up, clockwise (Flash rotation). HYPOTHESIS: 180 = down verified ("kneel down" prompt, 2026-11-25).
    int idx = int(std::lround(std::fmod(std::fmod(angleDeg, 360.0) + 360.0, 360.0) / 45.0)) % 8;
    char k[8];
    snprintf(k, sizeof k, "dir_%d", idx);
    return text::Mod(k);
}

std::string InputText(const Prompt& p, const std::string& keyLabel) {
    // Said as an instruction with the keys the player has (the user, 2026-11-28 / 11-29: "pulsa D", "flecha abajo";
    // never the mouse: "Mouse is a no go"). Mouse moves and quick (gyro) moves in a direction: that arrow key
    // (PerformDirection); rotations, mouse shakes and mouse buttons: Enter (PerformCurrent). The game's own keyboard
    // keys (E, Q, Space, movement keys) are named as they are.
    const bool mouseButton = keyLabel == "LMB" || keyLabel == "RMB" || keyLabel == "MMB";
    std::string base;
    switch (p.device) {
        case kDevStick:
            // The look icon's angle is always 330 and says nothing about where to look (02C: the clues were down):
            // "press Enter to look around" (the camera scan).
            if (p.gameplay == kGameplayHokami)
                base = text::Mod("in_look_around");
            else if (p.gameplay == kGameplayStickWiggle)
                base = text::Mod(p.deviceId == 1 ? "in_wiggle_enter" : "in_wiggle_keys");
            else if (p.action == kActRotation)
                base = text::Mod(p.rotation >= 0 ? "in_rotate_cw" : "in_rotate_ccw");
            else
                base = p.deviceId == 1 ? text::Format("in_arrow_dir", DirName(p.angle))
                                       : text::Format("in_keys_dir", DirName(p.angle));
            break;
        case kDevGyro: base = text::Format("in_gyro_arrow", DirName(p.angle)); break;
        case kDevButton:
        case kDevKeyboard:
        case kDevXboxButton:
            base = keyLabel.empty() ? text::Mod("in_unknown") : mouseButton ? text::Mod("key_enter") : keyLabel;
            break;
        default: base = text::Mod("in_unknown"); break;
    }
    bool mouseMove = p.device == kDevStick && p.deviceId == 1 && p.action != kActRotation &&
                     p.gameplay != kGameplayHokami && p.gameplay != kGameplayStickWiggle;
    // One Enter does the whole mouse-button gesture (hold or repeat): "press Enter".
    if (mouseButton && p.device != kDevStick) return text::Format("in_press", base);
    // "Hold Q to look" only for the game's look hints; a labelled action of the same kind ("ANALIZAR" in the 02C knife
    // close-up, 2026-12-02) is a plain hold.
    if (IsLookHint(p) && p.device != kDevStick) return text::Format("in_look_hold", base);
    if (p.gameplay == kGameplayHokami && p.device != kDevStick) return text::Format("in_hold", base);
    if (mouseMove) return base;  // "down arrow": the arrow does the move (a hold too)
    if (p.behavior == kBehHold) return text::Format("in_hold", base);
    if (p.behavior == kBehMash) return text::Format("in_mash", base);
    if (p.device == kDevButton || p.device == kDevKeyboard || p.device == kDevXboxButton ||
        (p.device == kDevStick && p.deviceId != 1 && p.action != kActRotation && p.gameplay != kGameplayHokami &&
         p.gameplay != kGameplayStickWiggle))
        return text::Format("in_press", base);
    return base;
}

// On PC a pad-button prompt (iDeviceType 0) is drawn with the key the player bound to that button: the movie asks
// QD_UI_DATA.getKeyBinding(id) = QDF_GetVariable(VARTYPE_INT, "iKeyBinding_<button>") (extract/as3 GLOBAL_ACTION_01,
// QD_UI_DATA.as). Special keys (Shift, Space…) are drawn as textures, so the code is the only reliable source.
int IntVariable(const gfx::Value& self, const std::string& var) {
    if (!gfx::IsObject(self)) return 0;
    gfx::Value args[2];
    args[0].type = gfx::kInt;
    args[0].i = 2;  // VARTYPE_INT
    args[1].type = gfx::kString;
    args[1].s = var.c_str();
    gfx::Value r;
    if (!gfx::Invoke(self, "QDF_GetVariable", &r, args, 2)) return 0;
    int code = int(gfx::ToNumber(r, 0));
    args[1].type = 0;  // unmanaged: nothing to release
    args[1].s = nullptr;
    return code;
}

int BindingFor(const gfx::Value& self, int deviceId) {
    static const char* kNames[] = {nullptr, "Cross", "Circle", "Triangle", "Square", "L1", "L2", "R1", "R2"};
    if (deviceId < 1 || deviceId > 8) return 0;
    return IntVariable(self, std::string("iKeyBinding_") + kNames[deviceId]);
}

// QDKeyCode keyboard codes 2001..2083 are DirectInput scan codes + 2000; later ones are listed in QDKeyCode order.
struct KeyInfo {
    int scan;          // scan code, 0x100 = extended (E0 prefix)
    const char* name;  // mod string key, or null: the key's character
};
KeyInfo KeyFor(int code) {
    if (code > 2000 && code <= 2083) {
        int sc = code - 2000;
        switch (sc) {
            case 0x01: return {sc, "key_esc"};
            case 0x0e: return {sc, "key_backspace"};
            case 0x0f: return {sc, "key_tab"};
            case 0x1c: return {sc, "key_enter"};
            case 0x1d: return {sc, "key_ctrl"};
            case 0x2a: case 0x36: return {sc, "key_shift"};
            case 0x38: return {sc, "key_alt"};
            case 0x39: return {sc, "key_space"};
            case 0x3a: return {sc, "key_capslock"};
            default: return {sc, nullptr};
        }
    }
    switch (code - 2000) {
        case 106: return {0x11c, "key_enter"};
        case 107: return {0x11d, "key_ctrl"};
        case 118: return {0x138, "key_alt"};
        case 120: return {0x147, "key_home"};
        case 121: return {0x148, "key_up"};
        case 122: return {0x149, "key_pageup"};
        case 123: return {0x14b, "key_left"};
        case 124: return {0x14d, "key_right"};
        case 125: return {0x14f, "key_end"};
        case 126: return {0x150, "key_down"};
        case 127: return {0x151, "key_pagedown"};
        case 128: return {0x152, "key_insert"};
        case 129: return {0x153, "key_delete"};
    }
    return {0, nullptr};
}

// "LMB" / "RMB" for mouse buttons (QDKeyCode M_BUTTON_0 = 4, M_BUTTON_1 = 5), the key's name, or "".
std::string KeyLabelFor(int code) {
    if (code == 4) return "LMB";
    if (code == 5) return "RMB";
    if (code == 6) return "MMB";  // QDKeyCode M_BUTTON_2 (02K: "mash the middle button")
    KeyInfo k = KeyFor(code);
    if (!k.scan) return {};
    if (k.name) return text::Mod(k.name);
    UINT vk = MapVirtualKeyW(UINT(k.scan & 0xff), MAPVK_VSC_TO_VK);
    wchar_t ch = wchar_t(MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) & 0xffff);
    if (!ch) return {};
    char buf[8] = {};
    WideCharToMultiByte(CP_UTF8, 0, &ch, 1, buf, sizeof buf - 1, nullptr, nullptr);
    std::string out = buf;
    for (auto& c : out) c = char(toupper((unsigned char)c));
    return out;
}

void OnInit(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 2 || !gfx::IsObject(a[1])) return;
    const gfx::Value& d = a[1];
    LOG("iinit %p: %s", movie, gfx::Describe(d).c_str());
    Prompt p;
    p.key = gfx::GetString(d, "txt");
    p.type = GetInt(d, "type");
    p.behavior = GetInt(d, "iBehavior");
    p.device = GetInt(d, "iDeviceType");
    p.deviceId = GetInt(d, "iDeviceId");
    p.action = GetInt(d, "iActionType");
    p.gameplay = GetInt(d, "iGameplayType");
    p.angle = gfx::GetNumber(d, "moveVectorAngle", 0);
    p.rotation = gfx::GetNumber(d, "angleStickRotation", 0);
    p.start = gfx::GetNumber(d, "startStickRotation", 0);
    // A keyboard-type prompt below 2000 is a mouse input (InteractFactory: QDKeyCode 4/5/6 = left/right/middle).
    if (p.device == kDevKeyboard && p.deviceId >= 4 && p.deviceId <= 6) p.keyCode = p.deviceId;
    if (p.device == kDevButton) {
        p.keyCode = BindingFor(a[0], p.deviceId);
        LOG("iinit %p: button %d bound to %d", movie, p.deviceId, p.keyCode);
    }
    // A timed prompt binds keys the steering may be holding (W A S D): a held S chose "run to the garden" for the
    // player within 130 ms (02K front door, 2026-11-28). Let go at once.
    if (p.type == kTypeFight && facing::Steering()) {
        LOG("iinit %p: timed prompt; stopping the steering", movie);
        facing::CancelSteer();
    }
    std::lock_guard lk(g_mu);
    g_prompts[movie] = std::move(p);
}

void OnShow(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 1 || !gfx::IsObject(a[0])) return;
    {
        std::lock_guard lk(g_mu);
        auto it = g_prompts.find(movie);
        if (it == g_prompts.end()) return;
        it->second.visible = true;
        it->second.shownAt = GetTickCount();
        it->second.done = false;
        it->second.ended = false;
    }
    PendingShow ps;
    ps.obj = std::make_unique<gfx::Value>();
    ps.movie = movie;
    ps.since = GetTickCount();
    ps.gen = uiframe::Generation(movie);
    ps.obj->CopyFrom(a[0]);
    g_pending.push_back(std::move(ps));
}

void OnUpdate(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 2 || !gfx::IsObject(a[1])) return;
    std::lock_guard lk(g_mu);
    auto it = g_prompts.find(movie);
    if (it == g_prompts.end()) return;
    it->second.distance = gfx::GetNumber(a[1], "fDistance", -1);
    it->second.posX = gfx::GetNumber(a[1], "fPosX", 0);
    it->second.posY = gfx::GetNumber(a[1], "fPosY", 0);
}

// Progress of the player's input on a prompt (0..1) and the QTE timer.
void OnProgress(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 2 || !gfx::IsObject(a[1])) return;
    double v = gfx::GetNumber(a[1], "fValue", 0), t = gfx::GetNumber(a[1], "fTime", 0);
    std::lock_guard lk(g_mu);
    auto it = g_prompts.find(movie);
    if (it == g_prompts.end()) return;
    if (std::fabs(v - it->second.progress) > 0.05 || std::fabs(t - it->second.timer) > 0.1) {
        LOG("progress %p: value %.2f timer %.2f", movie, v, t);
        it->second.progress = v;
        it->second.timer = t;
    }
}

void DropPending(void* movie) {
    for (size_t i = 0; i < g_pending.size();) {
        if (g_pending[i].movie == movie) g_pending.erase(g_pending.begin() + i);
        else ++i;
    }
}

bool ActionFor(const std::string& key, world::Interaction& out, bool hiddenToo = false, double wantDist = -1);

std::atomic<DWORD> g_lastWin{0};
std::atomic<DWORD> g_lastStart{0};
std::string g_lastStartTarget;  // g_mu
// An action done in several steps shows its label on the first step only (03M: "REPTAR, mantén Q", then bare
// "mantén E" / "mantén Q" for each pull). A bare prompt right after a labelled win continues that action. (g_mu)
std::string g_chainLabel;
DWORD g_chainAt = 0;
constexpr DWORD kChainMs = 10000;  // the next step can take seconds to show (03M eye: 6.5 s)
std::map<std::string, std::string> g_spokenByKey;  // g_mu: last spoken line of each action key

void OnEvent(const char* what, void* movie, const gfx::Value*, unsigned) {
    LOG("%s %p", what, movie);
    if (!strcmp(what, "iwin")) g_lastWin = GetTickCount();
    if (!strcmp(what, "istart")) g_lastStart = GetTickCount();
    std::lock_guard lk(g_mu);
    auto it = g_prompts.find(movie);
    if (it == g_prompts.end()) return;
    Prompt& p = it->second;
    if (strcmp(what, "istart")) p.done = true;
    else g_lastStartTarget = p.target;
    if (!strcmp(what, "iwin") || !strcmp(what, "ilose")) {
        p.ended = true;
        if (movie == g_announced) g_announcedEnded = true;
    }
    if (!strcmp(what, "iwin") && p.type != kTypeFight && !IsLookHint(p)) {
        if (!p.label.empty()) g_chainLabel = p.label;
        if (!p.label.empty() || p.chained) g_chainAt = GetTickCount();
    }
    if (!strcmp(what, "iwin") && p.key.size() > 1) {  // done: no longer offered from the remembered list
        std::string k = p.key[0] == '$' ? p.key.substr(1) : p.key;
        world::Interaction act;
        bool havePos = ActionFor(p.key, act, false, p.distance);
        g_seen.erase(std::remove_if(g_seen.begin(), g_seen.end(),
                                    [&](const Seen& sn) {
                                        return sn.key == k && (!havePos || std::hypot(sn.pos.x - act.pos.x,
                                                                                       sn.pos.z - act.pos.z) < 1.0f);
                                    }),
                     g_seen.end());
    }
    if (!strcmp(what, "ihide") || !strcmp(what, "iclear")) p.hiddenAt = GetTickCount();
    if (!strcmp(what, "ihide") || !strcmp(what, "iclear")) {
        p.visible = false;
        DropPending(movie);
    } else if (!strcmp(what, "ilose")) {
        if (p.type == kTypeFight || p.visible) speech::SayEvent(text::Mod("prompt_failed"));
    }
}

void OnRelease(void* movie) {
    DropPending(movie);
    std::lock_guard lk(g_mu);
    g_prompts.erase(movie);
}

// "Use" alone does not say what: find the engine action carrying this label (an activation config is attached
// while it is usable), then the nearest named thing at its anchor: a point of interest ("slRDCTrashBin" ->
// "RDCTrash Bin") or a script object. Names are developer names (English).
std::string PrettyName(const std::string& n) { return text::DevName(n); }

// The engine action behind a prompt (same label key, visible, nearest to the player).
// wantDist: the prompt's own fDistance. Several actions can share a label (02C, 2026-12-02: two EXAMINAR by the body,
// more in the kitchen); the nearest one to the player named the prompt wrongly ("EXAMINAR (Kitchen Fallen Chair)"
// opened the magazine) and searches took the wrong prompt. With the distance known, the action whose distance to the
// camera matches it best is the prompt's (fDistance is the camera's distance: 02C body prompts 7.6 / 7.9 with the
// player 1.5 / 2.5 m away and the camera across the room).
bool ActionFor(const std::string& key, world::Interaction& out, bool hiddenToo, double wantDist) {
    std::string want = key.size() > 1 && key[0] == '$' ? key.substr(1) : key;
    world::Pose me;
    if (want.empty() || !world::PlayerPose(me)) return false;
    float bestD = 1e9f;
    bool found = false;
    int n = 0;
    world::Pose cam;
    const bool haveCam = wantDist >= 0 && world::CameraPose(cam);
    for (auto& a : world::Interactions()) {
        if (a.label != want || (!a.visible && !hiddenToo)) continue;
        float d = std::hypot(a.pos.x - me.pos.x, a.pos.z - me.pos.z);
        if (wantDist >= 0) {
            const world::Vec3& o = haveCam ? cam.pos : me.pos;
            float d3 = std::sqrt((a.pos.x - o.x) * (a.pos.x - o.x) + (a.pos.y - o.y) * (a.pos.y - o.y) +
                                 (a.pos.z - o.z) * (a.pos.z - o.z));
            static DWORD lastLog = 0;
            if (GetTickCount() - lastLog > 500 || n) {
                LOG("actionfor: %s want %.2f cand '%s' d2 %.2f d3 %.2f inter %d", want.c_str(), wantDist, a.name.c_str(),
                    d, d3, a.interactive);
                lastLog = GetTickCount();
            }
            ++n;
            d = std::fabs(d3 - float(wantDist));
        }
        if (d < bestD) {
            bestD = d;
            out = a;
            found = true;
        }
    }
    return found;
}

// The name of what an engine action at `at` acts on: its own point of interest ("sl…"), else the nearest point of
// interest within 2 m, else the nearest script object within 1.5 m. Distances in 3D (02C, 2026-12-02: the body's
// EXAMINAR took "Living Inscriptions", written on the wall 0.8 m above it, over "Living Body" by floor distance).
bool HandleName(const std::string& n) {  // camera / UI anchors, effects: not things the prompt acts on
    for (const char* k : {"Handle", "Fx", "Camera", "CAMERA", "Locator", "Shader", "GM ", "Fake", "Mocap"})
        if (n.find(k) != std::string::npos) return true;
    return false;
}

std::string NameAt(const world::Interaction& act, const std::vector<world::Interaction>& acts) {
    if (act.name.rfind("sl", 0) == 0) return HandleName(act.name) ? std::string() : PrettyName(act.name);
    std::string name;
    float nd = 2.0f;
    for (auto& a : acts) {
        if (a.name.rfind("sl", 0) != 0 || HandleName(a.name)) continue;
        float d = std::hypot(a.pos.x - act.pos.x, a.pos.y - act.pos.y, a.pos.z - act.pos.z);
        if (d < nd && std::fabs(a.pos.y - act.pos.y) < 2.0f) {
            nd = d;
            name = PrettyName(a.name);
        }
    }
    if (!name.empty()) return name;
    nd = 1.5f;
    for (auto& e : world::Instances(world::kScriptObject)) {
        float d = std::hypot(e.pos.x - act.pos.x, e.pos.y - act.pos.y, e.pos.z - act.pos.z);
        if (d < nd && std::fabs(e.pos.y - act.pos.y) < 1.5f && !HandleName(e.name)) {
            nd = d;
            name = PrettyName(e.name);
        }
    }
    return name;
}

// Action keys whose label only names the input ("PULSA REPETIDAMENTE"): the spoken instruction says it already, and
// they act on placeholder objects ("Fake Object", 02K fight).
bool GenericKey(const std::string& key) { return key == "$GUI_ACTION_MASH"; }

// Markus' parkour moves draw only the key ("pulsa Espacio", gameplay 4): the level's parkour points name the move
// ("zParkourClimb10b [73]", "zParkourDown02 [44]", "zParkourJump04 [51]"); the nearest one to the player says which
// (06MB docks, 2026-11-29). Empty when none is within 4 m.
std::string ParkourVerb() {
    world::Pose me;
    if (!world::PlayerPose(me)) return "";
    float best = 4.0f;
    std::string name;
    for (auto& z : world::Zones()) {
        std::string l = z.name;
        for (auto& c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (l.find("parkour") == std::string::npos) continue;
        for (auto& s : z.shapes) {
            float d = std::hypot(s.x - me.pos.x, s.z - me.pos.z);
            if (d < best && std::fabs(s.y - me.pos.y) < 2.5f) best = d, name = l;
        }
    }
    if (name.empty()) return "";
    // The game's own action words, in the player's language ("Subir", "Bajar", "Saltar"); asynchronous: the first
    // lookup may come back empty and the key is said bare that once.
    const char* key = name.find("climb") != std::string::npos  ? "GUI_ACTION_CLIMB"
                      : name.find("down") != std::string::npos ? "GUI_ACTION_GETDOWN"
                      : name.find("jump") != std::string::npos ? "GUI_ACTION_JUMP"
                                                               : nullptr;
    if (!key) return "";
    loc::Prefetch("GUI_ACTION_CLIMB"), loc::Prefetch("GUI_ACTION_GETDOWN"), loc::Prefetch("GUI_ACTION_JUMP");
    return loc::Translate(key);
}

std::string TargetName(const std::string& key, double wantDist) {
    if (GenericKey(key)) return {};
    world::Interaction act;
    if (!ActionFor(key, act, false, wantDist)) return {};
    return NameAt(act, world::Interactions());
}

// What an unlabelled prompt acts on (02C shower, 2026-12-02: the statue's prompt draws only an arrow, "flecha abajo"):
// the visible, usable engine action without a label whose distance to the camera matches the prompt's fDistance.
// Not the placeholder actions at the world origin (the look icon's sits at (0, 0, 1)). "" when none fits.
std::string UnlabelledTarget(double wantDist) {
    world::Pose cam;
    if (wantDist < 0 || !world::CameraPose(cam)) return {};
    auto acts = world::Interactions();
    const world::Interaction* best = nullptr;
    float bestD = 1.0f;  // within 1 m of the prompt's distance
    for (auto& a : acts) {
        if (!a.label.empty() || !a.visible || !a.interactive) continue;
        if (std::hypot(a.pos.x, a.pos.y, a.pos.z) < 1.5f) continue;
        float d3 = std::hypot(a.pos.x - cam.pos.x, a.pos.y - cam.pos.y, a.pos.z - cam.pos.z);
        float d = std::fabs(d3 - float(wantDist));
        if (d < bestD) bestD = d, best = &a;
    }
    return best ? NameAt(*best, acts) : std::string();
}

// The prompt is drawn: its texts are the translated label and, for keys, the key's name.
void Announce(const PendingShow& ps) {
    auto texts = gfx::CollectTexts(*ps.obj);
    static int dumps = 0;
    if (dumps++ < 3) gfx::DumpTree(*ps.obj, 14);
    std::lock_guard lk(g_mu);
    auto it = g_prompts.find(ps.movie);
    if (it == g_prompts.end()) return;
    Prompt& p = it->second;
    // The label is typed out letter by letter: the longest text is the label; a short one (≤ 3 bytes) is a key.
    std::string label, keyLabel;
    for (auto& t : texts) {
        std::string c = text::Clean(t);
        if (c.size() > label.size()) label = c;
    }
    for (auto& t : texts) {
        std::string c = text::Clean(t);
        if (!c.empty() && c.size() <= 3 && c != label) keyLabel = c;
    }
    // Buttons drawn as a mouse icon have no key text: Triangle = left mouse button ("hold left click to analyze"),
    // R2 = right mouse button (mind palace / GPS), from the game's PC tutorial texts.
    if (keyLabel.empty() && (p.device == kDevButton || p.device == kDevKeyboard) && label.size() > 3) {
        if (p.deviceId == 3) keyLabel = "LMB";
        else if (p.deviceId == 8) keyLabel = "RMB";
    }
    // The player's binding names the key exactly (special keys are drawn as pictures without text).
    if (p.keyCode) {
        std::string bound = KeyLabelFor(p.keyCode);
        if (!bound.empty()) {
            if (label == keyLabel || (label.size() <= 3 && keyLabel.empty())) label.clear();
            keyLabel = bound;
        }
    }
    if (GenericKey(p.key) && !InputText(p, keyLabel).empty()) label.clear();
    // A key prompt without a label draws only the key ("Q").
    if (keyLabel.empty() && !label.empty() && label.size() <= 3) {
        keyLabel = label;
        label.clear();
    }
    // Kara's planned moves (marker view) act on people; the nearest named point is furniture ("Alice Lamp Floor").
    // Timed (fight) prompts are scripted choices: the nearest named point is unrelated ("Downstairs Window 01").
    // Markus' clue hint points at the next graffiti, not at whatever locator is nearest ("SIGUIENTE GRAFITI (Alias Prop)").
    if (label.empty() && p.gameplay == kGameplayParkour) label = ParkourVerb();
    bool clue = p.key.rfind("$GUI_ACTION_CLUE", 0) == 0;
    std::string target = analysis::InMarkerView() || p.type == kTypeFight || clue ? std::string() : TargetName(p.key, p.distance);
    std::string line = label;
    if (!target.empty() && !line.empty()) line += " (" + target + ")";
    std::string input = InputText(p, keyLabel);
    p.label = label;
    p.target = target;
    p.chained = false;
    if (label.empty() && !input.empty() && p.type != kTypeFight && !IsLookHint(p) && !g_chainLabel.empty() &&
        GetTickCount() - g_chainAt < kChainMs) {
        line = g_chainLabel;
        p.chained = true;
    }
    // An unlabelled prompt says what it acts on when the engine knows ("Shower Statue, down arrow").
    if (line.empty() && !input.empty() && p.key.size() < 2 && p.type != kTypeFight && !IsLookHint(p) &&
        p.gameplay != kGameplayParkour && !analysis::InMarkerView() && !analysis::Active() &&
        !reconstruct::Active())  // not clue markers / reconstruction events ("Clues Carlos 02": their views say them)
        line = UnlabelledTarget(p.distance);
    if (!input.empty()) line += line.empty() ? input : ", " + input;
    LOG("prompt %p: '%s' (key %s, dist %.1f)", ps.movie, line.c_str(), p.key.c_str(), p.distance);
    if (!label.empty() && p.gameplay != kGameplayParkour) LearnLabel(p.key, label);
    if (line.empty()) return;
    if (!label.empty() && p.gameplay != kGameplayHokami && p.type != kTypeFight) {
        world::Interaction act;
        if (ActionFor(p.key, act, false, p.distance)) {
            std::string k = p.key.size() > 1 && p.key[0] == '$' ? p.key.substr(1) : p.key;
            Seen sn{k, label, target, act.pos, GetTickCount()};
            bool found = false;
            for (auto& o : g_seen)
                if (o.key == k && std::hypot(o.pos.x - act.pos.x, o.pos.z - act.pos.z) < 0.7f) o = sn, found = true;
            if (!found) g_seen.push_back(sn);
            if (g_seen.size() > 64) g_seen.erase(g_seen.begin());
        }
    }
    p.spoken = line;
    p.keyLabel = keyLabel;
    if (p.key.size() > 1) g_spokenByKey[p.key] = line;
    // The game hides and re-shows prompts as the player moves (one per spot, neighbours take turns): say the same
    // prompt again only after a while. QTE / fight prompts are always said.
    static std::map<std::string, DWORD> said;
    DWORD now = GetTickCount();
    auto it2 = said.find(line);
    // A step after a won one is new even when its line is the same (crawling: "mantén E", "mantén Q", "mantén E").
    DWORD win = g_lastWin;
    bool wonSince = it2 != said.end() && win && win - it2->second < 0x80000000u;
    bool repeat = it2 != said.end() && now - it2->second < 15000 && !wonSince;
    said[line] = now;
    // Composite action: a prompt that appears while the player (the mod) holds another one belongs to it ("hold
    // Shift" then "hold the mouse up" to open a window, verified 2026-11-27): perform it too.
    if (gesture::HoldActive() && !IsLookHint(p) && !Holding(ps.movie)) {
        g_autoPerform.push_back(ps.movie);
        LOG("prompt %p: follows a held prompt, performing it", ps.movie);
    }
    if (repeat && p.type != kTypeFight) return;
    // Markus' clue hint ("SIGUIENTE GRAFITI, mantén Mayúsculas") is drawn again and again: it does not take Enter from
    // a real action announced just before (05M fence, 2026-11-28: Enter held Shift instead of AGACHARSE).
    auto isClue = [](const Prompt& q) { return q.key.rfind("$GUI_ACTION_CLUE", 0) == 0; };
    bool keepOther = false;
    // (Not only just before: 05M gap, 2026-11-28: the hint redrawn 10 s after PRECONSTRUIR took Enter from it.)
    if (isClue(p) && g_announced && g_announced != ps.movie) {
        auto an = g_prompts.find(g_announced);
        keepOther = an != g_prompts.end() && an->second.visible && !an->second.ended && !isClue(an->second);
        if (!keepOther && an != g_prompts.end())
            LOG("prompt: clue hint takes 'announced' from '%s' (visible %d ended %d)", an->second.spoken.c_str(),
                an->second.visible, an->second.ended);
    }
    if (!IsLookHint(p) && p.type != kTypeFight && !keepOther) {
        g_announced = ps.movie;
        g_announcedAt = now;
        g_announcedSpoken = line;
        g_announcedKey = p.key;
        g_announcedEnded = false;
    }
    if (DoorKey(p.key)) {
        size_t o = line.find(" ("), c = o == std::string::npos ? o : line.find(')', o);
        if (c != std::string::npos) {
            std::string dev;
            for (char ch : line.substr(o + 2, c - o - 2))
                if (ch != ' ') dev += ch;
            g_doorTargets.push_back({dev, now});
            if (g_doorTargets.size() > 32) g_doorTargets.erase(g_doorTargets.begin());
        }
    }
    speech::SayEvent(line);
}

std::string LongestText(const gfx::Value& v) {
    std::string label;
    for (auto& t : gfx::CollectTexts(v)) {
        std::string c = text::Clean(t);
        if (c.size() > label.size()) label = c;
    }
    return label;
}

// Labels are typed out letter by letter: read every 200 ms from 300 ms and announce once two reads agree
// (at most 2.5 s).
void Frame(void* cur) {
    if (g_pending.empty()) return;
    DWORD now = GetTickCount();
    for (size_t i = 0; i < g_pending.size();) {
        PendingShow& ps = g_pending[i];
        if (ps.Stale()) {
            g_pending.erase(g_pending.begin() + i);
            continue;
        }
        if (ps.movie != cur) {  // movie affinity (uiframe::Current): read in its own movie's frame
            ++i;
            continue;
        }
        DWORD age = now - ps.since;
        // Fight / QTE prompts last about a second (02K, 2026-11-27: the key was said at timer 0.48 of 1.0): say them
        // on their first frame when the input is known without reading the label (bound key, mouse direction).
        // A fight prompt with a label (two at once: "open the door, D" or "run to the garden, S", 02K) needs it: read
        // it quickly instead (from 120 ms, every 100 ms).
        bool fast = false, fight = false;
        {
            std::lock_guard lk(g_mu);
            auto it = g_prompts.find(ps.movie);
            fight = it != g_prompts.end() && it->second.type == kTypeFight;
            fast = fight && (it->second.key.size() <= 1 || GenericKey(it->second.key)) &&
                   (it->second.keyCode != 0 || it->second.device == kDevStick || it->second.device == kDevGyro);
        }
        if (fast && ps.reads == 0) {
            Announce(ps);
            g_pending.erase(g_pending.begin() + i);
            continue;
        }
        if (age < (fight ? 120u + DWORD(ps.reads) * 100u : 300u + DWORD(ps.reads) * 200u)) {
            ++i;
            continue;
        }
        std::string label = LongestText(*ps.obj);
        bool settled = ps.reads > 0 && label == ps.lastLabel && !label.empty();
        ps.lastLabel = label;
        ++ps.reads;
        if (!settled && age < 2500) {
            ++i;
            continue;
        }
        Announce(ps);
        g_pending.erase(g_pending.begin() + i);
    }
}

void OnTrace(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 2) return;
    std::string tag = gfx::ToString(a[1]);
    if (tag == "QD_UI_DATA.QDF_OnRelease" || tag == "GLOBAL_ACTION_01.QDF_OnRelease" || tag == "QD_UI_DATA.QDF_Kill")
        OnRelease(movie);
#ifdef DBHA_DEV
    // Engine callers of the timed-choice / QTE countdowns (RE for the timed-actions assist, 2026-12-02): the engine
    // invokes these AS3 methods synchronously, so the native stack here holds its timer code. Twice per method.
    if (tag == "MP_TEXTBLOCK_01.QDF_setTimerValue" || tag == "GLOBAL_ACTION_01.QDF_setProgressValue") {
        static std::map<std::string, int> stacks;
        if (stacks[tag]++ < 2) {
            void* fr[48] = {};
            USHORT k = RtlCaptureStackBackTrace(0, 48, fr, nullptr);
            std::string line;
            const uintptr_t base = hooks::Base();
            for (USHORT i = 0; i < k; ++i) {
                uintptr_t a = reinterpret_cast<uintptr_t>(fr[i]);
                char b[24];
                if (a >= base && a < base + 0x4000000) snprintf(b, sizeof b, " exe+%llx", (unsigned long long)(a - base));
                else snprintf(b, sizeof b, " %llx", (unsigned long long)a);
                line += b;
            }
            LOG("stack %s:%s", tag.c_str(), line.c_str());
        }
    }
#endif
    // Discovery log, rate-limited per method.
    static std::map<std::string, int> counts;
    int c = ++counts[tag];
    if (c > 8 && c % 500) return;
    std::string arg = n >= 3 ? gfx::Describe(a[2]) : "";
    if (arg.size() > 600) arg.resize(600);
    LOG("trace %s #%d %p %s", tag.c_str(), c, movie, arg.c_str());
}

std::string SideText(double x) {
    // fPosX: screen position, negative = left (observed -0.43 for a prompt on the left, 2026-11-25).
    if (x < -0.5) return text::Mod("side_left");
    if (x < -0.15) return text::Mod("side_slight_left");
    if (x > 0.5) return text::Mod("side_right");
    if (x > 0.15) return text::Mod("side_slight_right");
    return text::Mod("side_ahead");
}

}  // namespace

// The Actions view: prompts drawn now, then actions in reach whose prompt is not drawn (off screen, or another
// spot's prompt shown): the game attached their activation, so they can be used from about here. Choosing one of
// those makes it the focus; Enter then turns / walks to it until its prompt is drawn, and performs it.
struct ActEntry {
    void* movie = nullptr;  // drawn prompt, or null
    std::string text, key, name;
    world::Vec3 pos;
    float dist = 0;
};
std::string g_selEntry;  // text of the chosen entry (the list is rebuilt on every step)

std::vector<ActEntry> ActionEntriesLocked() {
    std::vector<ActEntry> v;
    std::vector<std::string> drawnKeys;
    for (auto& [m, p] : g_prompts)
        if (p.visible && !p.spoken.empty()) {
            ActEntry e;
            e.movie = m;
            e.text = p.spoken + ", " + SideText(p.posX);
            e.dist = p.distance < 0 ? 0 : float(p.distance);
            e.key = p.key;
            v.push_back(e);
            drawnKeys.push_back(p.key.size() > 1 && p.key[0] == '$' ? p.key.substr(1) : p.key);
        }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.dist < b.dist; });
    world::Pose me;
    if (!world::PlayerPose(me)) return v;
    auto acts = world::Interactions();
    std::vector<ActEntry> more;
    for (auto& a : acts) {
        if (a.label.empty()) continue;
        if (a.visible && std::find(drawnKeys.begin(), drawnKeys.end(), a.label) != drawnKeys.end()) continue;
        float dx = a.pos.x - me.pos.x, dz = a.pos.z - me.pos.z;
        float d = std::sqrt(dx * dx + dz * dz);
        if (d > 8 || std::fabs(a.pos.y - me.pos.y) > 2.2f) continue;
        ActEntry e;
        e.key = a.label;
        e.name = NameAt(a, acts);
        e.pos = a.pos;
        e.dist = d;
        float fwd = dx * me.fx + dz * me.fz, right = dx * -me.fz + dz * me.fx;
        float deg = std::atan2(right, fwd) * 57.29578f;
        char rel[8];
        snprintf(rel, sizeof rel, "rel_%d", int(std::lround((deg < 0 ? deg + 360 : deg) / 45.0f)) % 8);
        e.text = LabelFor(a.label) + (e.name.empty() ? "" : " (" + e.name + ")") + ", " +
                 text::Plural("distance_m", int(std::lround(d))) + ", " + text::Mod(rel);
        bool dup = false;
        // Same text at another spot is another action (02C, 2026-12-01: the body's EXAMINAR and the inscriptions'
        // EXAMINAR both took the nearest locator's name; one of them was dropped from the list).
        for (auto& o : more) dup |= o.text == e.text && std::hypot(o.pos.x - e.pos.x, o.pos.z - e.pos.z) < 0.5f;
        if (!dup) more.push_back(e);
    }
    DWORD now = GetTickCount();
    for (auto& sn : g_seen) {
        if (now - sn.at > 180000) continue;
        float dx = sn.pos.x - me.pos.x, dz = sn.pos.z - me.pos.z;
        float d = std::sqrt(dx * dx + dz * dz);
        if (d > 10 || std::fabs(sn.pos.y - me.pos.y) > 2.2f) continue;
        bool drawn = false;  // drawn now: listed above
        for (auto& [m, p] : g_prompts)
            if (p.visible && (p.key == sn.key || p.key == "$" + sn.key)) {
                world::Interaction act;
                if (ActionFor(p.key, act, false, p.distance) && std::hypot(act.pos.x - sn.pos.x, act.pos.z - sn.pos.z) < 0.7f)
                    drawn = true;
            }
        if (drawn) continue;
        ActEntry e;
        e.key = sn.key;
        e.name = sn.name;
        e.pos = sn.pos;
        e.dist = d;
        float fwd = dx * me.fx + dz * me.fz, right = dx * -me.fz + dz * me.fx;
        float deg = std::atan2(right, fwd) * 57.29578f;
        char rel[8];
        snprintf(rel, sizeof rel, "rel_%d", int(std::lround((deg < 0 ? deg + 360 : deg) / 45.0f)) % 8);
        e.text = sn.label + (e.name.empty() ? "" : " (" + e.name + ")") + ", " +
                 text::Plural("distance_m", int(std::lround(d))) + ", " + text::Mod(rel);
        bool dup = false;
        // Same text at another spot is another action (02C, 2026-12-01: the body's EXAMINAR and the inscriptions'
        // EXAMINAR both took the nearest locator's name; one of them was dropped from the list).
        for (auto& o : more) dup |= o.text == e.text && std::hypot(o.pos.x - e.pos.x, o.pos.z - e.pos.z) < 0.5f;
        if (!dup) more.push_back(e);
    }
    std::sort(more.begin(), more.end(), [](auto& a, auto& b) { return a.dist < b.dist; });
    v.insert(v.end(), more.begin(), more.end());
    return v;
}

void SelectStep(int delta) {
    std::lock_guard lk(g_mu);
    auto v = ActionEntriesLocked();
    if (v.empty()) {
        speech::Say(delta == 0 ? text::Mod("cat_actions") + ". " + text::Mod("no_prompts") : text::Mod("no_prompts"));
        return;
    }
    int n = int(v.size()), i = 0;
    if (delta != 0) {
        for (; i < n; ++i)
            if (v[i].text == g_selEntry || (v[i].movie && v[i].movie == g_selected)) break;
        if (i == n) i = delta > 0 ? 0 : n - 1;  // nothing chosen yet: start at an end
        else i = ((i + delta) % n + n) % n;
    }
    const ActEntry& e = v[i];
    g_selEntry = e.text;
    g_selectedAt = GetTickCount();
    if (e.movie) {
        g_selected = e.movie;
        g_selectedSpoken = g_prompts[e.movie].spoken;
        g_selectedKey = e.key;
        g_focusAt = 0;  // an explicit choice replaces the place walked to
    } else {
        g_selected = nullptr;
        g_focusKey = e.key;
        g_focusPos = e.pos;
        g_focusName = e.name.empty() ? LabelFor(e.key) : e.name;  // an unnamed prompt: its label (01MB "COGER")
        g_focusAt = GetTickCount();
        g_search = {};
    }
    std::string out = e.text;
    if (delta == 0) out = text::Mod("cat_actions") + ", " + std::to_string(n) + ". " + out;
    else out += ". " + text::NofM(i + 1, n);
    speech::Say(out);
}

bool AnyVisibleLocked() {
    for (auto& [m, p] : g_prompts)
        if (p.visible && !IsLookHint(p)) return true;
    return false;
}

// Timed (fight) prompts: QTEs, drawn until won, lost or hidden. Called by the main thread every frame: never blocks.
bool TimedVisible() {
    static std::atomic<bool> last{false};
    std::unique_lock lk(g_mu, std::try_to_lock);
    if (!lk.owns_lock()) return last;
    bool t = false;
    for (auto& [m, p] : g_prompts) t = t || (p.visible && !p.ended && p.type == kTypeFight);
    last = t;
    return t;
}

bool AnyVisible() {
    std::lock_guard lk(g_mu);
    for (auto& [m, p] : g_prompts)
        if (p.visible) return true;
    return false;
}

// A locator name without its copy number: "Take Eye (2)" / "Take Eye 01" -> "Take Eye".
std::string BaseName(std::string s) {
    auto trim = [&] { while (!s.empty() && s.back() == ' ') s.pop_back(); };
    trim();
    if (!s.empty() && s.back() == ')') {
        size_t open = s.rfind(" (");
        if (open != std::string::npos && s.find_first_not_of("0123456789", open + 2) == s.size() - 1) s.erase(open);
    }
    trim();
    size_t d = s.size();
    while (d > 0 && isdigit((unsigned char)s[d - 1])) --d;
    if (d < s.size() && d > 0 && s[d - 1] == ' ') s.erase(d - 1);
    return s;
}

void ListVisible() {
    std::vector<const Prompt*> v;
    std::lock_guard lk(g_mu);
    for (auto& [m, p] : g_prompts)
        if (p.visible && !p.spoken.empty()) v.push_back(&p);
    if (v.empty()) {
        speech::Say(text::Mod("no_prompts"));
        return;
    }
    std::sort(v.begin(), v.end(), [](const Prompt* a, const Prompt* b) { return a->distance < b->distance; });
    std::string out;
    for (const Prompt* p : v) {
        if (!out.empty()) out += ". ";
        out += p->spoken;
        if (p->distance >= 0) out += ", " + text::Plural("distance_m", int(std::lround(p->distance)));
        out += ", " + SideText(p->posX);
    }
    speech::Say(out);
}

namespace {
// ---- Focus search: the action the player walked to is not drawn. The game draws a prompt only within its
// activation radius, angle range and screen zone (re/NAV_RE.md 6.2), so the mod walks to the target, then to points
// around it, turning the camera to it each time, until the prompt appears; then performs it.

// The drawn prompt of the focused place's engine action, or null. g_mu held.
// Two locator names share a word of 5 letters or more, ignoring case ("Sit At Computer", "Computer Connor").
bool SharesWord(const std::string& a, const std::string& b) {
    auto words = [](const std::string& s) {
        std::vector<std::string> w;
        std::string cur;
        for (char c : s + " ") {
            if (isalpha((unsigned char)c)) cur += char(tolower((unsigned char)c));
            else {
                // Not the level designers' state prefixes: 05K names its spots "No Memory ...", "Lost ...", "Reset
                // ..." (2026-11-29: a search for "No Memory Alice Closet Door" took "No Memory Big Room Door 02A").
                // Nor room names: everything in a room carries it (02C, 2026-12-01: "Kitchen Fallen Chair" passed for
                // "Kitchen Baseball Bat").
                static const char* kStop[] = {"memory", "reset", "hokami", "watch", "first", "floor", "second",
                                              "kitchen", "living", "bedroom", "corridor", "bathroom", "house", "studio",
                                              "entrance", "garden", "basement", "office", "street", "garage"};
                bool stop = std::find_if(std::begin(kStop), std::end(kStop), [&](const char* s) { return cur == s; }) !=
                            std::end(kStop);
                if (cur.size() >= 5 && !stop) w.push_back(cur);
                cur.clear();
            }
        }
        return w;
    };
    auto wb = words(b);
    for (auto& x : words(a))
        if (std::find(wb.begin(), wb.end(), x) != wb.end()) return true;
    return false;
}

// The engine point a prompt names ("DEJAR (Reset Workshop Tray), ..." -> slResetWorkshopTray), found by name: a
// hidden prompt's action has no label to find it by.
bool AnchorNamed(const std::string& spoken, world::Interaction& out) {
    size_t open = spoken.find(" (");
    size_t close = open == std::string::npos ? std::string::npos : spoken.find(')', open);
    if (close == std::string::npos) return false;
    std::string want = BaseName(spoken.substr(open + 2, close - open - 2));
    world::Pose me;
    if (want.empty() || !world::PlayerPose(me)) return false;
    float bestD = 1e9f;
    for (auto& a : world::Interactions()) {
        if (BaseName(PrettyName(a.name)) != want) continue;
        float d = std::hypot(a.pos.x - me.pos.x, a.pos.z - me.pos.z);
        if (d < bestD) bestD = d, out = a;
    }
    return bestD < 1e8f;
}

bool DoorKey(const std::string& k);

// Another drawn prompt takes the same input (02C, 2026-12-02: the body's EXAMINAR and the knife's beside it were both
// "down arrow" and both interactive; the drag went to both, the knife won and the body's failed). A sighted player steps
// on until only the wanted one is drawn: the search does not perform while this holds. g_mu held.
bool ClashLocked(void* movie) {
    auto it = g_prompts.find(movie);
    if (it == g_prompts.end()) return false;
    const Prompt& p = it->second;
    for (auto& [m, q] : g_prompts) {
        if (m == movie || !q.visible || q.ended || IsLookHint(q) || q.type == kTypeFight) continue;
        if (q.device == p.device && q.deviceId == p.deviceId && q.action == p.action && q.gameplay == p.gameplay &&
            std::fabs(q.angle - p.angle) < 1 && std::fabs(q.rotation - p.rotation) < 1 && q.keyCode == p.keyCode) {
            static std::string last;  // once per pair (checked every tick while walking)
            if (last != p.spoken + q.spoken) {
                last = p.spoken + q.spoken;
                LOG("search: '%s' shares its input with '%s'; not yet", p.spoken.c_str(), q.spoken.c_str());
            }
            return true;
        }
    }
    return false;
}

// maxD: how far from the focus a prompt's action may sit. While walking only one on the spot counts (02C, 2026-12-01:
// a search for "Living Body" performed the knife's EXAMINAR, drawn first on the way, 1 m from the body); on arrival
// the nearest within 1.5 m.
// ownOnly (while walking): not a prompt that names another thing. A neighbour sharing a word can be drawn first at the
// spot and take the input before the place's own prompt (02C, session 31: walking to "Corridor Kitchen Door Blood",
// "ANALIZAR (Corridor Living Door Blood)" was drawn and performed; the kitchen door's own came 0.5 s later). On
// arrival both count, and one naming the place wins.
const Prompt* FocusPromptLocked(void*& movie, float maxD = 1.5f, bool ownOnly = false) {
    auto acts = world::Interactions();
    world::Pose me;
    const bool haveMe = world::PlayerPose(me);
    float bestD = maxD;
    const Prompt* best = nullptr;
    for (auto& [m, p] : g_prompts) {
        if (!p.visible || p.key.size() < 2) continue;
        std::string want = p.key[0] == '$' ? p.key.substr(1) : p.key;
        // A door is opened by "ABRIR" or "ENTRAR" (02K: Alice's door offers ENTRAR; the detour waited for ABRIR).
        auto isDoorKey = [](const std::string& k) { return DoorKey(k); };
        if (!g_focusKey.empty() && want != g_focusKey && !(isDoorKey(want) && isDoorKey(g_focusKey))) continue;
        // A prompt naming the focused place itself ("HACER (1FTodd Bed)") beats a neighbour's at the same spot.
        // Scanner names and prompt targets name the same locator with different copy numbers ("Take Eye (2)" vs
        // "(Take Eye 01)", "Motel Room Door Ext (2)" vs "(Motel Room Door Ext)"): compare without them.
        bool named = false, related = false;
        if (!g_focusName.empty()) {
            size_t open = p.spoken.rfind(" (");
            size_t close = open == std::string::npos ? std::string::npos : p.spoken.find(')', open);
            if (close != std::string::npos) {
                std::string pt = BaseName(p.spoken.substr(open + 2, close - open - 2));
                std::string fb = BaseName(g_focusName);
                // The scanner strips storey prefixes ("1FTodd Bed" -> "Todd Bed"): a suffix match is enough.
                named = !fb.empty() && pt.size() >= fb.size() && pt.compare(pt.size() - fb.size(), fb.size(), fb) == 0;
                // An object's prompt often names a spot beside it by another locator sharing a word ("Computer
                // Connor" -> "SENTARSE (Sit At Computer)", 03C; its anchor is the chair, ~2 m away).
                related = !named && SharesWord(pt, fb);
            }
        }
        if (ownOnly && !named && p.spoken.find(" (") != std::string::npos) continue;
        for (auto& a : acts) {
            if (a.label != want) continue;
            float raw = std::hypot(a.pos.x - g_focusPos.x, a.pos.z - g_focusPos.z);
            float dyRef = std::fabs(a.pos.y - g_focusPos.y);
            // An action anchored on the player (05M graffiti EXAMINE: always 0.3 m from Markus, wherever he stands)
            // does not say where it belongs: take it for a destination within 8 m, if it appeared after that
            // destination was chosen (one already up belongs to where the player stands: Qr Code 04's EXAMINAR stopped
            // a walk to the plank behind the fence).
            // Not a prompt that names another thing (02C: the chair's EXAMINAR, anchored by Connor walking past it).
            // A shared word is not enough here: the anchor says nothing about where the action belongs (02C, session
            // 31: a search for "Corridor Kitchen Door Blood" performed "ANALIZAR (Living Carlos Blood)", drawn on the
            // way and anchored on Connor).
            const bool namesOther = !named && p.spoken.find(" (") != std::string::npos;
            if (haveMe && !namesOther && p.shownAt >= g_focusAt && std::hypot(a.pos.x - me.pos.x, a.pos.z - me.pos.z) < 0.6f &&
                std::fabs(a.pos.y - me.pos.y) < 2.0f && std::hypot(g_focusPos.x - me.pos.x, g_focusPos.z - me.pos.z) < 8.0f) {
                raw = 0.5f;
                dyRef = 0;
            }
            // The place's prompt may be anchored at its approach spot (05M: graffiti EXAMINE sits at the zone on the
            // street, 4.5 m below and in front of the locator on the wall).
            if (g_hasApproach) {
                float ra = std::hypot(a.pos.x - g_focusApproach.x, a.pos.z - g_focusApproach.z);
                if (ra <= 2.5f && std::fabs(a.pos.y - g_focusApproach.y) < 2.5f) {
                    raw = std::min(raw, ra * 0.2f);
                    dyRef = 0;
                }
            }
            // Without the action's key, a neighbour's prompt must not stand in for it: accept only a prompt naming
            // the focused thing, or one whose action sits on it.
            // A place (point of interest) has its own prompt: one naming another place is a neighbour's. An object or a
            // person is often named differently by its prompt (object "Todd Room Guitar", prompt "(Guitare)").
            bool other = !named && p.spoken.find(" (") != std::string::npos;
            // A prompt naming another thing counts only when its action sits on the chosen spot (02C, 2026-12-01: the
            // bat's search took "EXAMINAR (Kitchen Fallen Chair)" 1 m away; the body's own prompt, named after the
            // inscriptions locator, sits on the body and still counts).
            if (other && !related && raw > 0.6f) continue;
            if (g_focusKey.empty() && !named && !(related && raw <= 2.5f) &&
                (g_focusIsPlace ? (raw > 0.6f || other) : raw > 1.2f))
                continue;
            float d = raw - (named ? 1.0f : 0.0f);
            if (d < bestD && dyRef < 1.5f) {
                bestD = d;
                best = &p;
                movie = m;
            }
        }
    }
    return best;
}

bool ExitVisibleLocked(void*& movie) {
    for (auto& [m, p] : g_prompts)
        if (p.visible && p.key == "$GUI_ACTION_EXITGUI") {
            movie = m;
            return true;
        }
    return false;
}

void SearchStepLocked() {  // walk to the next search point; g_mu held
    world::Vec3 t = g_focusPos;
    world::Vec3 pt = t;
    float arrive = 0.8f;
    // A target high above the player (05M graffiti up on a wall, 2026-11-28): its prompt shows only while the camera
    // can look up at it, which it cannot from right below (pitch at its limit). Search from the player's floor, back
    // from the wall by about its height.
    world::Pose me;
    float above = world::PlayerPose(me) ? t.y - me.pos.y : 0.0f;
    // Never for a door: a door on another storey is reached by walking up to it (05K, 2026-11-29: "Reset Back Door"
    // upstairs, searched from the basement floor below it; the go-to pushed Kara through the basement wall and she
    // fell out of the world).
    const bool high = above > 2.2f && !g_search.door;
    const float radius = high ? std::clamp(above * 1.2f, 2.5f, 5.0f) : 1.1f;
    if (g_search.attempt <= 0 && g_search.door && std::hypot(t.x - me.pos.x, t.z - me.pos.z) > 1.2f) {
        // A door has a point on each side ("...Door 01A" in the corridor, "...01B" in the room); the one chosen may
        // be behind the closed door (05K, 2026-11-29: from inside the big room the corridor-side point had no path).
        // First stand 1 m from it on the player's side, at the player's height.
        float dx = me.pos.x - t.x, dz = me.pos.z - t.z, len = std::hypot(dx, dz);
        pt = {t.x + dx / len, me.pos.y, t.z + dz / len};
        arrive = 0.6f;
    } else if (g_search.attempt <= 0 && g_hasApproach) {
        pt = g_focusApproach;  // the place's own spot to stand on (its script zone)
    } else if (g_search.attempt > 0 || high) {
        // Sides relative to the first approach: the near side, left, right, far side, `radius` from the target.
        static const float kAngle[] = {0, 0, 90, -90, 180};
        float dx = g_search.from.x - t.x, dz = g_search.from.z - t.z, len = std::hypot(dx, dz);
        if (len < 0.01f) dx = 1, dz = 0, len = 1;
        float r = kAngle[std::max(0, g_search.attempt)] * 0.0174533f, c = std::cos(r), sn = std::sin(r);
        float ux = (dx * c - dz * sn) / len, uz = (dx * sn + dz * c) / len;
        pt = {t.x + ux * radius, high ? me.pos.y : t.y, t.z + uz * radius};
        arrive = high ? 0.8f : 0.35f;
    }
    void* exitMovie = nullptr;
    if (ExitVisibleLocked(exitMovie)) {  // a close-up / reading view: walking is impossible until it is left
        LOG("search: leaving a view first");
        g_autoPerform.push_back(exitMovie);
        g_search.phase = 0;
        g_search.since = GetTickCount() + 1500;  // wait for the view to close
        g_search.attempt -= 1;                   // this step is retried
        return;
    }
    LOG("search: attempt %d to (%.2f, %.2f)", g_search.attempt, pt.x, pt.z);
    facing::CancelSteer();  // a straight-line steer left from an earlier walk would cancel this one
    g_search.phase = 0;
    g_search.since = GetTickCount();
    autowalk::WalkTo(pt, g_focusName, arrive);
}

void StartSearchLocked() {
    world::Pose me;
    if (!world::PlayerPose(me)) return;
    // A close-up view that has no exit yet (02C, 2026-12-02: the inscriptions close-up waits for its ANALIZAR; a search
    // for the bat walked five times from inside it, "Detenido a 11 metros"): no walk can start. Say so instead.
    if (!g_search.active && !(world::CinematicCameraLayers() == 0 && world::GameplayCameraInput() == 1)) {
        void* exitMovie = nullptr;
        bool drawn = false;
        for (auto& [m, q] : g_prompts) drawn |= q.visible && !q.ended && !IsLookHint(q);
        if (drawn && !ExitVisibleLocked(exitMovie)) {
            LOG("search: a view with no exit is open; not searching");
            speech::Say(text::Mod("leave_stuck"));
            g_focusAt = 0;
            return;
        }
    }
    float d = std::hypot(g_focusPos.x - me.pos.x, g_focusPos.z - me.pos.z);
    if (!g_search.active) {
        g_search = {};
        g_search.active = true;
        g_search.from = me.pos;
        g_search.attempt = d > 1.3f ? 0 : 1;  // already next to it: go round
        speech::Say(text::Mod("prompt_searching"));
        if (d <= 4.0f) {  // in reach: first only turn the camera to it
            g_search.attempt -= 1;
            g_search.phase = 1;
            g_search.since = GetTickCount();
            LOG("search: facing it first (%.1f m)", d);
            facing::Face(g_focusPos);
            return;
        }
    }
    SearchStepLocked();
}

// A door on the way to `target` not yet opened on this route; true when a door search started (g_mu held).
bool OpenDoorLocked(const world::Vec3& target, const Resume& resume) {
    world::Pose me;
    if (!world::PlayerPose(me)) return false;
    DWORD now0 = GetTickCount();
    if (std::hypot(g_route.target.x - target.x, g_route.target.z - target.z) > 1.5f || now0 - g_route.at > 180000)
        g_route = {target, now0, {}};
    if (g_route.doors.size() >= kMaxRouteDoors) return false;
    auto tried = [](const world::Vec3& p) {
        for (auto& d : g_route.doors)
            if (std::hypot(d.x - p.x, d.z - p.z) < 1.0f && std::fabs(d.y - p.y) < 2.0f) return true;
        return false;
    };
    // Candidates: doors that prompted "open" lately, points of interest and scene objects named "...Door...". The
    // blocking door is the one nearest the destination (the room's own door), not the nearest to the player (02K,
    // 2026-11-27: walking to Alice opened Todd's door next to the player instead of Alice's).
    DWORD now = GetTickCount();
    Seen cand;
    const Seen* best = nullptr;
    float bestScore = 1e9f;
    float meToTarget = std::hypot(me.pos.x - target.x, me.pos.z - target.z);
    // Doors are named after their room ("Alice Room Door", "Corridor Door Alice"): a door sharing a word with the
    // destination's name ("Alice") is its door (02K: the toilet door next to Alice's room was taken by distance).
    auto words = [](const std::string& n) {
        std::vector<std::string> out;
        std::string w;
        for (char c : n + " ") {
            if (isalnum((unsigned char)c)) w += char(tolower((unsigned char)c));
            else {
                if (w.size() >= 3 && w != "door" && w != "room" && w != "the") out.push_back(w);
                w.clear();
            }
        }
        return out;
    };
    auto destWords = words(resume.walkOnly ? resume.walkName : resume.name);
    auto consider = [&](const world::Vec3& pos, const std::string& name, const std::string& label,
                        const char* key = "GUI_ACTION_OPEN", bool exit = false) {
        // The blocking door is on the destination's storey (02K: the front door downstairs was picked for Alice).
        // An exit / the nearest door around may be on the player's storey: the way out to stairs (04K: Connor in the
        // motel reception, room 28 upstairs; the reception door was never tried).
        bool storeyOk = std::fabs(pos.y - target.y) <= 2.2f || (exit && std::fabs(pos.y - me.pos.y) <= 2.2f);
        if (tried(pos) || !storeyOk) return;
        // Doors of furniture and machines are not ways through ("Washing Machine Door", 03K).
        std::string ln = name;
        for (auto& c : ln) c = char(tolower((unsigned char)c));
        for (const char* f : {"machine", "washing", "fridge", "oven", "cupboard", "cabinet", "wardrobe",
                              "locker", "closet", "drawer", "car ", "truck", "dryer",
                              // named locked by the level designers (05M ship, 2026-11-28: "Boat Cabin Door Locked -
                              // 06" was circled for a minute; it plays a "locked" clip and never opens)
                              "locked",
                              // a lift is not a way through the level (01C, 2026-12-01: "Lift Door" was taken for a
                              // terrace target; the search walked Connor into the lift, a nudge there and he fell
                              // out of the world)
                              "lift", "elevator"})
            if (ln.find(f) != std::string::npos) return;
        float d = std::hypot(pos.x - me.pos.x, pos.z - me.pos.z);
        float toTarget = std::hypot(pos.x - target.x, pos.z - target.z);
        // A door is on the way: not farther from the target than me. A building's exit ("MARCHARSE" at the
        // laundromat's door, 03K) may lie the other way: the nearest one, after any door on the way.
        if (exit ? d > 15.0f : (d > 12.0f || toTarget > meToTarget + 1.5f)) return;
        float score = exit ? 50.0f + d : toTarget + 0.5f * d;
        for (auto& w : words(name))
            if (std::find(destWords.begin(), destWords.end(), w) != destWords.end()) score -= 5.0f;
        if (score >= bestScore) return;
        bestScore = score;
        cand = {key, label, name, pos, now};
        best = &cand;
    };
    // The room plan first (features/rooms): the first door not yet opened on the route through the rooms. A target
    // on another storey: the route to the nearest stairs on this storey.
    {
        const world::Vec3 goal = rooms::GoalOnStorey(me.pos, target);
        // Door families the game offered lately (their prompts were drawn): the current phase's doors.
        std::vector<std::string> prefer, known;
        for (auto it = g_doorTargets.rbegin(); it != g_doorTargets.rend(); ++it) {
            if (now - it->second > 600000) continue;
            if (std::find(known.begin(), known.end(), it->first) == known.end()) known.push_back(it->first);
            std::string f = rooms::Family(it->first);
            if (std::find(prefer.begin(), prefer.end(), f) == prefer.end()) prefer.push_back(f);
        }
        if (!prefer.empty()) LOG("route: door families seen lately: %s%s", prefer[0].c_str(), prefer.size() > 1 ? "..." : "");
        for (auto& d : rooms::Plan(me.pos, goal, prefer, known, g_route.doors)) {
            if (tried(d.pos)) continue;
            cand = {"GUI_ACTION_OPEN", LabelFor("GUI_ACTION_OPEN"), PrettyName(d.name), d.pos, now};
            // Its prompt as the game last showed it, when seen: "AL PASILLO" said as "ABRIR" (05K, 2026-11-29).
            for (auto& sn : g_seen)
                if (DoorKey(sn.key) && !sn.label.empty() && std::hypot(sn.pos.x - d.pos.x, sn.pos.z - d.pos.z) < 0.8f &&
                    std::fabs(sn.pos.y - d.pos.y) < 2.0f)
                    cand.key = sn.key, cand.label = sn.label;
            best = &cand;
            bestScore = -1e9f;  // the plan's door wins over the heuristics below
            LOG("route: room plan: door '%s' next", d.name.c_str());
            break;
        }
    }
    for (auto& sn : g_seen)
        if (sn.key == "GUI_ACTION_OPEN" && now - sn.at <= 300000) consider(sn.pos, sn.name, sn.label);
    for (auto& a : world::Interactions())
        if (a.name.rfind("sl", 0) == 0 && a.name.find("Door") != std::string::npos)
            consider(a.pos, PrettyName(a.name), LabelFor("GUI_ACTION_OPEN"));
    for (auto& o : world::Instances(world::kScriptObject))
        if (o.name.find("Door") != std::string::npos || o.name.find("door") != std::string::npos)
            consider(o.pos, PrettyName(o.name), LabelFor("GUI_ACTION_OPEN"));
    for (auto& a : world::Interactions())
        if (a.visible && (a.label == "GUI_ACTION_LEAVE" || a.label == "GUI_ACTION_EXIT"))
            consider(a.pos, PrettyName(a.name), LabelFor(a.label), a.label == "GUI_ACTION_LEAVE" ? "GUI_ACTION_LEAVE"
                                                                                                 : "GUI_ACTION_EXIT",
                     true);
    // No door on the way: the nearest door around, whichever side (inside a building its exit may lie away from the
    // target; the laundromat's "leave" action only shows next to the door, 03K). Its prompt may be "open", "enter"
    // or "leave" (all door keys).
    if (!best) {
        for (auto& a : world::Interactions())
            if (a.name.rfind("sl", 0) == 0 && a.name.find("Door") != std::string::npos)
                consider(a.pos, PrettyName(a.name), LabelFor("GUI_ACTION_OPEN"), "GUI_ACTION_OPEN", true);
        // Scenery doors (script objects) only when no engine door point is around: they have no action of their own
        // (05K, 2026-11-29: "Door Storage Room 04" was chosen again and again over the storeroom's corridor door
        // point "No Memory Store Door 01B").
        if (!best)
            for (auto& o : world::Instances(world::kScriptObject))
                if (o.name.find("Door") != std::string::npos || o.name.find("door") != std::string::npos)
                    consider(o.pos, PrettyName(o.name), LabelFor("GUI_ACTION_OPEN"), "GUI_ACTION_OPEN", true);
        if (best) LOG("route: no door on the way; trying the nearest door around");
    }
    if (!best) return false;
    LOG("route: no path to (%.1f, %.1f); opening '%s' first (door %zu)", target.x, target.z, best->name.c_str(),
        g_route.doors.size() + 1);
    g_route.doors.push_back(best->pos);
    g_resume = resume;
    g_resume.at = 0;
    g_focusKey = best->key;
    g_focusName = best->name;
    g_focusPos = best->pos;
    g_focusAt = now;
    g_search = {};
    g_search.active = true;
    g_search.door = true;
    g_search.attempt = -1;  // turn to it first
    g_search.phase = 1;
    g_search.since = now;
    g_search.from = me.pos;
    speech::Say(text::Format("door_first", best->label + (best->name.empty() ? "" : " (" + best->name + ")")));
    facing::Face(best->pos);
    return true;
}

// A door-like prompt key: "ABRIR", "ENTRAR", "MARCHARSE", "SALIR" and the room ones ("AL PASILLO" =
// GUI_ACTION_TOCORRIDOR, "AL TALLER" = GUI_ACTION_TOWORKSHOP: 05K).
bool DoorKey(const std::string& k) {
    std::string w = k.size() > 1 && k[0] == '$' ? k.substr(1) : k;
    return w == "GUI_ACTION_OPEN" || w == "GUI_ACTION_ENTER" || w == "GUI_ACTION_LEAVE" || w == "GUI_ACTION_EXIT" ||
           w.rfind("GUI_ACTION_TO", 0) == 0;
}

// The door being searched for is out of reach: a closed door right next to the player comes first (05K, 2026-11-29:
// from a storeroom to the big room the detour chose the big room's door; the storeroom's own "AL PASILLO" door was
// never tried). The final destination (g_resume) stays; the far door may be tried again after. g_mu held.
bool NearDoorLocked() {
    world::Pose me;
    if (!world::PlayerPose(me)) return false;
    if (g_route.nearDoors >= 2) {
        LOG("route: door out of reach; no more doors next to the player on this route");
        return false;
    }
    ++g_route.nearDoors;
    const world::Vec3 farDoor = g_focusPos;
    auto tried = [&](const world::Vec3& p) {
        for (auto& d : g_route.doors)
            if (std::hypot(d.x - p.x, d.z - p.z) < 1.0f && std::fabs(d.y - p.y) < 2.0f) return true;
        return false;
    };
    DWORD now = GetTickCount();
    const Seen* best = nullptr;
    float bestD = 6.0f;
    for (auto& sn : g_seen) {
        if (!DoorKey(sn.key) || now - sn.at > 300000 || tried(sn.pos)) continue;
        std::string ln = sn.name;
        for (auto& c : ln) c = char(tolower((unsigned char)c));
        if (ln.find("lift") != std::string::npos || ln.find("elevator") != std::string::npos) continue;
        if (std::fabs(sn.pos.y - me.pos.y) > 2.2f) continue;
        float d = std::hypot(sn.pos.x - me.pos.x, sn.pos.z - me.pos.z);
        if (d < bestD) bestD = d, best = &sn;
    }
    if (!best) return false;
    // The far door was not opened: it may be tried again once this one is.
    std::erase_if(g_route.doors, [&](const world::Vec3& d) {
        return std::hypot(d.x - farDoor.x, d.z - farDoor.z) < 1.0f && std::fabs(d.y - farDoor.y) < 2.0f;
    });
    Seen door = *best;
    LOG("route: door '%s' out of reach; opening '%s' next to the player first", g_focusName.c_str(),
        door.name.c_str());
    g_route.doors.push_back(door.pos);
    g_focusKey = door.key.size() > 1 && door.key[0] == '$' ? door.key.substr(1) : door.key;
    g_focusName = door.name;
    g_focusPos = door.pos;
    g_focusAt = now;
    g_search = {};
    g_search.active = true;
    g_search.door = true;
    g_search.attempt = -1;  // turn to it first
    g_search.phase = 1;
    g_search.since = now;
    g_search.from = me.pos;
    speech::Say(text::Format("door_first", door.label + (door.name.empty() ? "" : " (" + door.name + ")")));
    facing::Face(door.pos);
    return true;
}

// autowalk: the engine found no path (main thread). A door on the way is opened first, then the same walk or
// search goes on.
bool OnPathError(const world::Vec3& target, const std::string& name, float arrive) {
    std::lock_guard lk(g_mu);
    if (g_search.active && g_search.door) return NearDoorLocked();  // the door itself is out of reach
    // The destination is a door: it is what to reach, not something to open on the way (05K, 2026-11-28: "Intro
    // Door" of Zlatko's house detoured to "Door Hall Main Entrance" behind it and never took its LLAMAR).
    const std::string& dest = g_search.active ? g_focusName : name;
    if (dest.find("Door") != std::string::npos || dest.find("door") != std::string::npos) {
        LOG("route: no path to the door '%s' itself: no detour", dest.c_str());
        return false;
    }
    Resume r{g_focusKey, g_focusName, g_focusPos, 0, !g_search.active, arrive, target, name};
    return OpenDoorLocked(g_search.active ? g_focusPos : target, r);
}

// The search found the focus prompt `m`: perform that one. PerformCurrent alone would take a prompt "just announced"
// first (05K, 2026-11-29: a door search for the big room's door performed the storeroom door 02A announced on the
// way). Borrows the selection like the composite actions in Tick. Called with g_mu held through `lk`; returns unlocked.
void PerformFound(std::unique_lock<std::mutex>& lk, void* m) {
    void* prevSel = g_selected;
    std::string prevSpoken = g_selectedSpoken, prevKey = g_selectedKey;
    DWORD prevAt = g_selectedAt;
    auto it = g_prompts.find(m);
    if (it != g_prompts.end()) {
        g_selected = m;
        g_selectedSpoken = it->second.spoken;
        g_selectedKey = it->second.key;
        g_selectedAt = GetTickCount();
    }
    lk.unlock();
    PerformCurrent();
    lk.lock();
    if (g_selected == m) {
        g_selected = prevSel;
        g_selectedSpoken = prevSpoken;
        g_selectedKey = prevKey;
        g_selectedAt = prevAt;
    }
    // Done with that place, as when Enter performs the focus prompt itself: the next Enter takes what is drawn (05K,
    // 2026-11-29: a minute after the search opened Alice's cupboard, Enter with nothing drawn searched the cupboard
    // again and walked Kara out of her hiding spot). A door search keeps it: the walk resumes after the door.
    if (!g_search.door) g_focusAt = 0;
    lk.unlock();
}

}  // namespace

void Tick() {
    std::unique_lock lk(g_mu);
    while (!g_autoPerform.empty()) {
        void* m = g_autoPerform.front();
        g_autoPerform.pop_front();
        auto it = g_prompts.find(m);
        if (it != g_prompts.end() && it->second.visible && !Holding(m)) {
            // PerformCurrent takes the selected prompt: borrow the selection for this one, then give the player's
            // own choice back (a stale borrowed slot later took Enter, 05M 2026-11-28).
            void* prevSel = g_selected;
            std::string prevSpoken = g_selectedSpoken;
            DWORD prevAt = g_selectedAt;
            g_selected = m;
            g_selectedSpoken = it->second.spoken;
            g_selectedAt = GetTickCount();
            lk.unlock();
            PerformCurrent();
            lk.lock();
            if (g_selected == m) {
                g_selected = prevSel;
                g_selectedSpoken = prevSpoken;
                g_selectedAt = prevAt;
            }
            return;
        }
    }
    DWORD now = GetTickCount();
    if (!g_search.active && g_resume.at && now >= g_resume.at) {
        Resume r = g_resume;
        g_resume = {};
        g_search = {};
        LOG("route: door handled; resuming %s '%s'", r.walkOnly ? "walk to" : "search for",
            (r.walkOnly ? r.walkName : r.name).c_str());
        g_focusKey = r.key;  // the destination is the focus again (Enter performs its action there)
        g_focusName = r.name;
        g_focusPos = r.pos;
        g_focusAt = now;
        if (r.walkOnly) {
            lk.unlock();
            autowalk::WalkTo(r.walkPos, r.walkName, r.arrive);
            return;
        }
        StartSearchLocked();
        return;
    }
    // A walk to the focused place (B) passes where its prompt is drawn: stop there, the player performs it with Enter
    // (05M Qr Code 03, 2026-11-28: EXAMINAR showed 4 m out; Markus walked on under the wall and lost it).
    if (!g_search.active && g_focusAt && g_focusWalkStopped != g_focusAt) {
        DWORD st = autowalk::StartedAt();
        if (st && st - g_focusAt < 2000 && now - st > 600) {
            void* m = nullptr;
            const Prompt* fp = FocusPromptLocked(m, 0.6f, true);
            world::Interaction act;
            if (fp && fp->visible && !fp->spoken.empty() && (!ActionFor(fp->key, act, false, fp->distance) || act.interactive) &&
                !ClashLocked(m)) {
                LOG("walk: '%s' drawn on the way to '%s'; stopping here", fp->spoken.c_str(), g_focusName.c_str());
                g_focusWalkStopped = g_focusAt;
                autowalk::Cancel(true);
                lk.unlock();
                speech::Say(text::Mod("walk_arrived"));
                return;
            }
        }
    }
    // A straight-line steer (no navmesh path to the walk target) reaches a way across - a drop, climb or jump
    // drawn after the target was set: stop there and say it; Enter performs it (05M roof, 2026-11-28: the steer
    // paced along the edge for 30 s past "DEJARSE CAER" and ended "Atascado").
    if (!g_search.active && g_focusAt && facing::Steering()) {
        for (auto& [m, p] : g_prompts) {
            if (!p.visible || p.ended || p.spoken.empty() || LONG(p.shownAt - g_focusAt) <= 0 ||
                p.shownAt == g_steerStoppedFor)
                continue;
            static const char* kWays[] = {"GETDOWN", "CLIMB", "JUMP", "GETUP", "CRAWL", "CROUCH", "SLIDE", "DROP",
                                          "GOOVER", "STEPOVER", "SQUEEZE", "LADDER", "VAULT"};
            bool way = false;
            for (const char* w : kWays) way |= p.key.find(w) != std::string::npos;
            if (!way) continue;
            g_steerStoppedFor = p.shownAt;
            g_announced = m;  // Enter performs it (announced after the walk target was set)
            g_announcedAt = now;
            std::string said = p.spoken;
            LOG("walk: way across '%s' drawn while steering to '%s'; stopping", said.c_str(), g_focusName.c_str());
            lk.unlock();
            facing::CancelSteer();
            speech::Say(text::Format("walk_way_found", said));
            return;
        }
    }
    if (!g_search.active) return;
    // The place's own scene played while the search walked (02C, 2026-12-02: "Corridor Kitchen Door Blood": its
    // sequence 0201C_sHokamiKitchenDoorBlood played and the search walked on round the place). Not at the scene
    // itself: a clue's prompt can be drawn just after its scene starts (02C Living Body: sequence 0201C_sLivingBody at
    // 307.4 s, its prompt at 307.9 s, then performed). 2.5 s later with no prompt of the place drawn, the search ends
    // and so does its walk (session 31: it waited for the walk in progress, 12 s, and the walk went on after it).
    if (!g_search.door && !g_search.scene.empty() && now - g_search.sceneAt > 2500) {
        void* m = nullptr;
        if (!FocusPromptLocked(m)) {
            LOG("search: the place's scene '%s' played; not going round '%s'", g_search.scene.c_str(),
                g_focusName.c_str());
            g_search.active = false;
            g_focusAt = 0;
            autowalk::Cancel(true);
            facing::CancelSteer();
            lk.unlock();
            speech::Say(text::Mod("search_scene_played"));
            return;
        }
    }
    if (g_search.phase == 0) {  // walking
        bool moving = autowalk::Active() || facing::Steering();
        // The prompt appeared on the way and the game would take it now: stop walking and perform it.
        // Only the engine's interactive action takes the input: the prompt's own action, matched by its distance
        // (02C, 2026-12-02: the body's EXAMINAR was performed while the knife's beside it was the interactive one;
        // the drag failed the body and opened the knife).
        if (moving && now - g_search.since > 600) {
            void* m = nullptr;
            const Prompt* fp = FocusPromptLocked(m, 0.6f, true);
            world::Interaction act;
            if (fp && fp->visible && !fp->spoken.empty() && (!ActionFor(fp->key, act, false, fp->distance) || act.interactive) &&
                !ClashLocked(m)) {
                LOG("search: prompt drawn while walking (attempt %d)", g_search.attempt);
                autowalk::Cancel(true);
                facing::CancelSteer();
                g_search.active = false;
                if (g_search.door) g_resume.at = now + 3000;
                PerformFound(lk, m);
                return;
            }
        }
        if ((moving && now - g_search.since < 45000) || now - g_search.since < 600) return;
        if (moving) {  // a walk that never ends: stop it and go on
            autowalk::Cancel();
            facing::CancelSteer();
        }
        // (No path: autowalk's path-error handler, OnPathError, has already turned this into a door search.)
        g_search.phase = 1;
        g_search.since = now;
        facing::Face(g_focusPos);
        return;
    }
    if (g_search.phase == 1) {  // facing (a turn that cannot settle is given 4 s)
        if ((facing::Busy() && now - g_search.since < 4000) || now - g_search.since < 300) return;
        g_search.phase = 2;
        g_search.since = now;
        return;
    }
    if (now - g_search.since < 1200) return;  // settling: prompts appear after a moment
    void* movie = nullptr;
    if (FocusPromptLocked(movie) && !ClashLocked(movie)) {  // a clash: on to the next spot around the place
        LOG("search: prompt drawn after attempt %d", g_search.attempt);
        g_search.active = false;
        if (g_search.door) g_resume.at = now + 3000;  // let the door open, then go on to the place
        PerformFound(lk, movie);
        return;
    }
    // At the door with no prompt drawn: doors that open by themselves when someone comes near (01MB, Carl's house,
    // 2026-12-01: the detour stood at "Liv Entrance Door", which slid open, then circled it and looked around; the
    // coffee table walk was dropped). Go on to the destination once; a door that stays shut fails the path again and
    // gets the full search then.
    if (g_search.door && g_search.attempt == 0 && !g_route.quickResumed && (!g_resume.name.empty() ||
                                                                             !g_resume.walkName.empty())) {
        g_route.quickResumed = true;
        const world::Vec3 door = g_focusPos;
        std::erase_if(g_route.doors, [&](const world::Vec3& d) {
            return std::hypot(d.x - door.x, d.z - door.z) < 1.0f && std::fabs(d.y - door.y) < 2.0f;
        });
        LOG("search: no prompt at door '%s' (may open by itself); going on", g_focusName.c_str());
        g_search.active = false;
        g_resume.at = now + 500;
        return;
    }
    if (++g_search.attempt > kSearchSides) {
        // A door search that found nothing: the way on may be open anyway (the door opened by itself while the
        // search went round it). Go on rather than look around.
        if (g_search.door && (!g_resume.name.empty() || !g_resume.walkName.empty()) && !g_route.gaveUpResumed) {
            g_route.gaveUpResumed = true;
            LOG("search: door '%s' not found; going on to the destination", g_focusName.c_str());
            g_search.active = false;
            g_resume.at = now + 500;
            return;
        }
        LOG("search: gave up");
        g_search.active = false;
        g_focusAt = 0;
        lk.unlock();
        speech::Say(text::Mod("prompt_not_found"));
        // Then look around and list whatever can be done from here.
        if (!g_sweeping.exchange(true)) std::thread(Sweep).detach();
        return;
    }
    SearchStepLocked();
}

bool LeaveView() {
    std::lock_guard lk(g_mu);
    for (auto& [m, p] : g_prompts)
        if (p.visible && p.key == "$GUI_ACTION_EXITGUI") {
            LOG("prompts: leaving a view ('%s') before walking", p.spoken.c_str());
            g_autoPerform.push_back(m);
            speech::Say(text::Mod("leave_view"));
            return true;
        }
    return false;
}

bool Searching() {
    // The look-around after a search that found nothing counts too: B stops it (06CB, 2026-11-29: B during "Mirando
    // alrededor" started a walk to the chosen place instead).
    if (g_sweeping) return true;
    std::lock_guard lk(g_mu);
    return g_search.active || g_resume.at;
}

void CancelSearch() {
    g_sweeping = false;
    std::lock_guard lk(g_mu);
    g_search.active = false;
    g_resume = {};
}

bool EndPlaceSearch(unsigned long objectiveAt) {
    {
        std::lock_guard lk(g_mu);
        // Only an objective that came after the search began (a deferred older one is not news: 01MB, 2026-12-01,
        // it ended the wheelchair search 0.3 s after Enter).
        if (!g_search.active || g_search.door || LONG(objectiveAt - g_focusAt) < 1000) return false;
        LOG("search: a new objective while searching around '%s'; search ended", g_focusName.c_str());
        g_search.active = false;
        g_focusAt = 0;
    }
    autowalk::Cancel(true);
    facing::CancelSteer();
    return true;
}

namespace {
// Lowercase words of a dev name, split at CamelCase and non-letters ("0201C_sHokamiKitchenDoorBlood" -> hokami, kitchen,
// door, blood); words under 3 letters and anything with a digit are dropped.
std::vector<std::string> NameWords(const std::string& s) {
    std::vector<std::string> out;
    std::string w;
    bool digit = false;
    auto flush = [&] {
        if (w.size() >= 3 && !digit) out.push_back(w);
        w.clear();
        digit = false;
    };
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (std::isupper(c) && !w.empty() && !std::isupper(static_cast<unsigned char>(s[i - 1]))) flush();
        if (std::isalpha(c)) w += char(std::tolower(c));
        else if (std::isdigit(c)) w += char(c), digit = true;
        else flush();
    }
    flush();
    return out;
}
}  // namespace

void OnSequence(const std::string& sequence) {
    std::lock_guard lk(g_mu);
    if (!g_search.active || g_search.door || !g_focusIsPlace || !g_search.scene.empty()) return;
    // Words of the place that are not the building's: "House Kitchen Missing Knife" -> kitchen, missing, knife.
    static const char* kGeneric[] = {"house", "room", "the", "and"};
    std::vector<std::string> place;
    for (auto& w : NameWords(g_focusName))
        if (std::find_if(std::begin(kGeneric), std::end(kGeneric), [&](const char* g) { return w == g; }) ==
            std::end(kGeneric))
            place.push_back(w);
    if (place.empty()) return;
    // Only the sequence's name, not its clip ("0201C_sLivingKnife/HUB_START").
    auto seq = NameWords(sequence.substr(0, sequence.find('/')));
    size_t shared = 0;
    for (auto& w : place) shared += std::find(seq.begin(), seq.end(), w) != seq.end();
    // Every word of a one- or two-word place, else at least three ("Corridor Kitchen Door Blood" / HokamiKitchenDoorBlood:
    // kitchen, door, blood). A clue's idle loop sharing one word ("LivingKnife" for "Living Body") is not it.
    if (shared < std::min<size_t>(place.size(), 3)) return;
    LOG("search: sequence '%s' is the scene of '%s'", sequence.c_str(), g_focusName.c_str());
    g_search.scene = sequence;
    g_search.sceneAt = GetTickCount();
}

// Look around: turn the camera through 8 headings (45 degrees apart, from the current one) and let the prompts of
// whatever comes into view be drawn and recorded (g_seen); then read the Actions view.
namespace {
void Sweep() {
    speech::Say(text::Mod("sweep_start"));
    world::Pose me;
    if (world::CameraPose(me) || world::PlayerPose(me)) {
        world::Pose pl;
        world::Vec3 c = world::PlayerPose(pl) ? pl.pos : me.pos;
        float base = std::atan2(me.fx, me.fz);
        if (world::CameraPose(me)) base = std::atan2(-me.fx, -me.fz);  // camera locator: view = -Z
        for (int k = 1; k <= 8 && g_sweeping && !screens::MenuOpen(); ++k) {
            float a = base + k * 0.785398f;
            world::Vec3 t{c.x + std::sin(a) * 4, c.y + 0.8f, c.z + std::cos(a) * 4};
            facing::Face(t);
            for (int w = 0; w < 40 && facing::Busy() && g_sweeping; ++w) Sleep(50);
            Sleep(700);  // prompts are drawn a moment after their thing comes into view
        }
    }
    bool done = g_sweeping && !screens::MenuOpen();  // a menu (chapter end) opened meanwhile: stay silent
    g_sweeping = false;
    if (done) SelectStep(0);
}
}  // namespace

bool PerformDirection(double angle) {
    // Borrows the selection for the arrow's prompt, then gives the player's own choice back (06CB, 2026-11-29: the
    // arrow's SONDEAR stayed "chosen" once performed and gone; Enter on the next prompt, "SONDEAR, mantén Q", said
    // "that action is no longer shown").
    void* prevSel;
    std::string prevSpoken, prevKey;
    DWORD prevAt;
    void* pick = nullptr;
    {
        std::lock_guard lk(g_mu);
        prevSel = g_selected, prevSpoken = g_selectedSpoken, prevKey = g_selectedKey, prevAt = g_selectedAt;
        const Prompt* best = nullptr;
        // Several direction prompts can be drawn at once (a magazine: NEXT right, PAGE 1 down): the one whose
        // direction is the arrow pressed, else the newest.
        auto matches = [angle](const Prompt& p) {
            double d = std::fmod(std::fabs(p.angle - angle), 360.0);
            return std::min(d, 360.0 - d) <= 30.0;
        };
        for (auto& [m, p] : g_prompts)
            if (p.visible && !p.ended && p.device == kDevStick && p.action != kActRotation &&
                p.gameplay != kGameplayHokami && p.gameplay != kGameplayStickWiggle &&
                (!best || (matches(p) && !matches(*best)) ||
                 (matches(p) == matches(*best) && p.shownAt > best->shownAt)))
                best = &p, pick = m;
        if (!best) return false;
        g_selected = pick;
        g_selectedSpoken = best->spoken;
        g_selectedKey = best->key;
        g_selectedAt = GetTickCount();
        g_angleOverride = angle;
        LOG("perform: direction %.0f for '%s' (prompt wants %.0f)", angle, best->spoken.c_str(), best->angle);
    }
    PerformCurrent();
    std::lock_guard lk(g_mu);
    if (g_selected == pick) {
        g_selected = prevSel;
        g_selectedSpoken = prevSpoken;
        g_selectedKey = prevKey;
        g_selectedAt = prevAt;
    }
    return true;
}

unsigned long LastWinTick() { return g_lastWin; }
unsigned long LastStartTick() { return g_lastStart; }
std::string LastStartTarget() {
    std::lock_guard lk(g_mu);
    return g_lastStartTarget;
}

std::string SpokenFor(const std::string& key) {
    std::lock_guard lk(g_mu);
    auto it = g_spokenByKey.find(key);
    return it == g_spokenByKey.end() ? std::string() : it->second;
}

std::vector<std::pair<std::string, std::string>> VisibleActions() {
    std::vector<std::pair<std::string, std::string>> out;
    std::lock_guard lk(g_mu);
    for (auto& [m, p] : g_prompts)
        if (p.visible && !p.ended && !IsLookHint(p) && p.key.size() > 1) out.emplace_back(p.key, p.spoken);
    return out;
}

// The player performs a door prompt while a door search runs (Enter on the door just announced, 05K 2026-11-29): the
// door is what the search wanted, so the walk it interrupted goes on afterwards (it was dropped: Kara stood idle for
// two minutes of the countdown). g_mu held.
static void KeepResumeForDoorLocked(const Prompt& p) {
    if (!g_search.active || !g_search.door || !DoorKey(p.key) || g_resume.at) return;
    g_resume.at = GetTickCount() + 3000;
    LOG("perform: door '%s' during a door search; resuming the walk after it", p.spoken.c_str());
}

void PerformCurrent() {
    // An arrow's direction applies to this press only (an early return must not leave it for a later Enter).
    const double angleOverride = g_angleOverride;
    g_angleOverride = -1;
    gesture::Spec g;
    void* movie = nullptr;
    {
        std::lock_guard lk(g_mu);
        const Prompt* best = nullptr;
        auto sel = g_prompts.find(g_selected);
        if (g_selected && !(sel != g_prompts.end() && sel->second.visible && sel->second.spoken == g_selectedSpoken)) {
            // Same action shown again in another slot?
            for (auto it = g_prompts.begin(); it != g_prompts.end(); ++it)
                if (it->second.visible && it->second.spoken == g_selectedSpoken) {
                    g_selected = it->first;
                    sel = it;
                    break;
                }
            // Not shown anywhere: its slot may now hold another prompt (05M, 2026-11-28: the composite "hold the mouse
            // down" was auto-performed from a slot that then showed the clue hint; Enter took the hint over SUBIR).
            if (sel != g_prompts.end() && sel->second.spoken != g_selectedSpoken) sel = g_prompts.end();
        }
        if (sel != g_prompts.end() && sel->second.visible) {
            best = &sel->second;
            movie = g_selected;
        } else if (g_selected && GetTickCount() - g_selectedAt < 15000) {
            // The chosen prompt is hidden. If the engine still offers that action, walk to it (the game shows one
            // prompt per spot and hides the others); else never perform another action in its place.
            world::Interaction act;
            if (!g_selectedKey.empty() && ActionFor(g_selectedKey, act)) {
                LOG("perform: chosen '%s' hidden, walking to its anchor", g_selectedSpoken.c_str());
                g_selectedAt = GetTickCount();
                speech::Say(text::Mod("prompt_approach"));
                autowalk::WalkTo(act.pos, g_selectedSpoken, 0.8f);
                return;
            }
            g_selected = nullptr;
            speech::Say(text::Mod("prompt_gone"));
            return;
        }
        // Else the action the player walked to (scanner + F8): the drawn prompt whose engine action lies at that
        // place; if none is drawn, walk closer (prompts are drawn only on screen and one per spot).
        // A scripted prompt that appeared after that walk (no engine action behind it: the programming wall's "hold
        // Q", QTE prompts) is what the scene wants now: it wins over the old walk target (02K, 2026-11-27: Enter
        // searched the stairs again instead of pushing the wall).
        // Also later, as long as it came after the current walk target was set (05M gap: PRECONSTRUIR announced
        // 10 s before Enter; Enter searched around the old target instead).
        if (!best && g_announced &&
            (GetTickCount() - g_announcedAt < kAnnouncedMs || (g_focusAt && LONG(g_announcedAt - g_focusAt) > 0))) {
            auto an = g_prompts.find(g_announced);
            // The clue hint is redrawn beside every action: a real action on screen goes first (05M roof, 2026-11-28:
            // EXAMINAR and the hint announced 0.4 s apart, Enter held Shift + RMB and the view did not open).
            if (an != g_prompts.end() && an->second.key.rfind("$GUI_ACTION_CLUE", 0) == 0) {
                for (auto it = g_prompts.begin(); it != g_prompts.end(); ++it) {
                    const Prompt& q = it->second;
                    if (it == an || !q.visible || q.ended || IsLookHint(q) || q.key.rfind("$GUI_ACTION_CLUE", 0) == 0)
                        continue;
                    if (an->second.key.rfind("$GUI_ACTION_CLUE", 0) == 0 || q.shownAt > an->second.shownAt) {
                        LOG("perform: announced clue hint; taking '%s' instead", q.spoken.c_str());
                        an = it;
                    }
                }
            }
            if (an != g_prompts.end() && an->second.visible && !an->second.ended) {
                best = &an->second;
                movie = an->first;
                sel = an;
                if (g_focusAt) LOG("perform: '%s' just announced; dropping focus '%s'", best->spoken.c_str(),
                                   g_focusName.c_str());
                KeepResumeForDoorLocked(*best);
                g_focusAt = 0;
                g_search.active = false;
            } else if ((an == g_prompts.end() || (!an->second.ended && !IsLookHint(an->second))) &&
                       !g_announcedSpoken.empty() && GetTickCount() - g_announcedAt < kAnnouncedMs) {
                // Announced, then hidden as the player turned (05K, 2026-11-29: "COGER (Reset Plate)" shown on the
                // way to Luther, gone once Kara faced him; Enter searched around Luther). Search for that action.
                // Not a door passed on the way to something else: Enter at the destination is for the destination
                // (05K, 2026-11-29: at Alice's coat, Enter searched for "ABRIR (Reset Front Door)" heard in passing).
                const bool passingDoor = DoorKey(g_announcedKey) && g_focusAt && LONG(g_announcedAt - g_focusAt) > 0 &&
                                         g_focusName.find("Door") == std::string::npos &&
                                         g_focusName.find("door") == std::string::npos;
                if (passingDoor)
                    LOG("perform: '%s' was a door passed on the way to '%s'; not searching for it",
                        g_announcedSpoken.c_str(), g_focusName.c_str());
                world::Interaction act;
                if (g_announcedEnded) LOG("perform: '%s' was already performed", g_announcedSpoken.c_str());
                if (!passingDoor && !g_announcedEnded &&
                    (ActionFor(g_announcedKey, act, true) || AnchorNamed(g_announcedSpoken, act))) {
                    LOG("perform: '%s' just announced but hidden; searching for it", g_announcedSpoken.c_str());
                    std::string k = g_announcedKey;
                    g_focusKey = k.size() > 1 && k[0] == '$' ? k.substr(1) : k;
                    g_focusName = act.name.empty() ? g_announcedSpoken : PrettyName(act.name);
                    g_focusPos = act.pos;
                    g_focusAt = GetTickCount();
                    g_search = {};
                    StartSearchLocked();
                    return;
                }
            }
        }
        if (!best && g_focusAt) {
            for (auto& [m, p] : g_prompts) {
                world::Interaction act;
                // ...or one whose engine action sits at the place walked to: the scene's next step there (03C
                // reception: "CONECTAR, hold A" after the talk; Enter searched the desk instead).
                // Markus' clue hint is redrawn after every prompt and has no engine action: never "the scene's next
                // step" (05M roof, 2026-11-28: Enter held Shift + EXAMINAR, and the search view did not open).
                if (p.key.rfind("$GUI_ACTION_CLUE", 0) == 0) continue;
                bool scripted = p.key.empty() || !ActionFor(p.key, act, false, p.distance);
                bool atFocus = !scripted && std::hypot(act.pos.x - g_focusPos.x, act.pos.z - g_focusPos.z) < 3.0f;
                if (p.visible && !p.ended && !IsLookHint(p) && int(p.shownAt - g_focusAt) > 0 && (scripted || atFocus) &&
                    (!best || p.shownAt > best->shownAt)) {
                    best = &p;
                    movie = m;
                }
            }
            // Only a look-at hint drawn there: looking is what the place offers first (03C Hank's nameplate, 03K
            // pliers and washing machine show their action only after a look).
            if (!best && !AnyVisibleLocked() && GetTickCount() - g_lookDoneAt > kLookAgainMs)
                for (auto& [m, p] : g_prompts)
                    if (p.visible && !p.ended && IsLookHint(p) && int(p.shownAt - g_focusAt) > 0 &&
                        (!best || p.shownAt > best->shownAt)) {
                        best = &p;
                        movie = m;
                    }
            if (best && IsLookHint(*best)) {
                LOG("perform: look hint '%s' after the walk; keeping focus '%s'", best->spoken.c_str(),
                    g_focusName.c_str());
                sel = g_prompts.find(movie);
                g_lookDoneAt = GetTickCount();
                g_search.active = false;
            } else if (best) {
                LOG("perform: scripted prompt '%s' after the walk; dropping focus '%s'", best->spoken.c_str(),
                    g_focusName.c_str());
                sel = g_prompts.find(movie);
                KeepResumeForDoorLocked(*best);
                g_focusAt = 0;
                g_search.active = false;
            }
        }
        if (!best && g_focusAt && GetTickCount() - g_focusAt < 120000) {
            best = FocusPromptLocked(movie);
            if (best) {
                sel = g_prompts.find(movie);  // performed below like a chosen prompt
                g_focusAt = 0;                // done with that place: the next Enter takes what is drawn
                g_search.active = false;
            } else if (!g_focusIsPlace && AnyVisibleLocked() && [] {
                           // Only once next to it: from 3 m, Enter on "Victim" performed the dead Traci's EXAMINAR
                           // drawn beside Connor instead of walking to the victim (06CB, 2026-11-30).
                           world::Pose me;
                           return world::PlayerPose(me) &&
                                  std::hypot(g_focusPos.x - me.pos.x, g_focusPos.z - me.pos.z) < 1.8f;
                       }()) {
                // A person or object walked to that offers nothing while other prompts are drawn (Hank at the crime
                // scene, the knife's EXAMINAR on screen, 2026-11-27): Enter performs what is on screen.
                LOG("perform: focus '%s' offers nothing; taking the drawn prompt", g_focusName.c_str());
                g_focusAt = 0;
            } else if (g_search.attempt <= kSearchSides) {
                // Not drawn: prompts show only from some sides / with the thing on screen. Search around it; the
                // search performs the action itself once its prompt appears.
                StartSearchLocked();
                return;
            } else {
                LOG("perform: focus not drawn after searching, dropping it");
                g_focusAt = 0;  // the game offers nothing there now: fall back to what is drawn
            }
        }
        // Else the most recent visible prompt, but real actions before Markus' clue hint (05M: "SIGUIENTE GRAFITI" is
        // redrawn all the time; Enter held Shift instead of SUBIR) and before look-at hints ("Hokami": hold Q to look).
        auto rank = [](const Prompt& p) {
            return IsLookHint(p) ? 0 : p.key.rfind("$GUI_ACTION_CLUE", 0) == 0 ? 1 : 2;
        };
        for (auto& [m, p] : g_prompts)
            if (!(sel != g_prompts.end() && sel->second.visible) && p.visible &&
                (!best || rank(p) > rank(*best) || (rank(p) == rank(*best) && p.shownAt > best->shownAt))) {
                best = &p;
                movie = m;
            }
        if (!best) {  // Enter is also the menus' key: stay silent there
            // In any scanner view (06CB, 2026-11-29: at the tube after Hank's talk, with Places chosen, Enter said
            // nothing at all; the tube's prompt showed once Connor looked at it).
            if (!screens::MenuOpen() && !g_sweeping) {
                g_sweeping = true;
                std::thread(Sweep).detach();
            }
            return;
        }
        const Prompt& p = *best;
        g.behavior = p.behavior == kBehHold ? gesture::kHold : p.behavior == kBehMash ? gesture::kMash : gesture::kTap;
        if (p.device == kDevStick) {
            g.kind = p.action == kActRotation ? gesture::kRotate : gesture::kDrag;
            if (p.gameplay == kGameplayStickWiggle) g.kind = gesture::kWiggle;
            if (p.gameplay == kGameplayHokami) g.kind = gesture::kLook;
        } else if (p.device == kDevGyro) {
            g.kind = gesture::kGyro;
        } else {
            g.kind = gesture::kKey;
            g.key = p.keyLabel;
            if (p.keyCode == 4) g.key = "LMB";
            else if (p.keyCode == 5) g.key = "RMB";
            else if (p.keyCode == 6) g.key = "MMB";
            else g.scan = KeyFor(p.keyCode).scan;
        }
        // Several prompts can be drawn, but only the engine's best action is interactive: if the chosen one is not,
        // walk to it first (the player presses Enter again on arrival).
        world::Interaction act;
        if (ActionFor(p.key, act, false, p.distance) && !act.interactive) {
            LOG("perform: '%s' not interactive, walking to its anchor", p.spoken.c_str());
            speech::Say(text::Mod("prompt_approach"));
            autowalk::WalkTo(act.pos, p.spoken, 0.8f);
            return;
        }
        // Connor's scan ("ESCANEAR, hold the right button"): the scan view lasts only while the button is held and
        // its targets are analysed with the left button: the analysis assist does the whole sequence.
        if (p.key == "$GUI_ACTION_SCAN" && g.kind == gesture::kKey && g.key == "RMB") {
            LOG("perform: '%s' -> scan and analyse", p.spoken.c_str());
            analysis::ScanAndAnalyze();
            return;
        }
        g.angle = angleOverride >= 0 ? angleOverride : p.angle;
        g.rotation = p.rotation;
        g.start = p.start;
        LOG("perform: '%s' kind %d behavior %d angle %.0f rot %.0f key '%s'", p.spoken.c_str(), g.kind, g.behavior,
            g.angle, p.rotation, g.key.c_str());
        // A straight-line steer must not keep walking and turning the camera through the action (05M Qr Code 08,
        // 2026-11-28: it kept detouring inside the symbol view EXAMINAR opened).
        if (facing::Steering()) {
            LOG("perform: stopping the steer");
            facing::CancelSteer();
        }
        // Holds shown together are one composite action (Markus carrying Carl: hold Q and hold the mouse up at the
        // same time, 2026-11-27): hold every other one too.
        if (g.behavior == gesture::kHold) {
            g_holdingAt[movie] = GetTickCount();
            for (auto& [m, q] : g_prompts)
                // Not the clue hint ($GUI_ACTION_CLUE, "SIGUIENTE GRAFITI, mantén Mayúsculas" in 05M): it stays on
                // screen beside every action and is never part of one (it was held with EXAMINAR, 2026-11-28).
                if (m != movie && q.visible && !q.ended && q.behavior == kBehHold && !IsLookHint(q) &&
                    q.key != "$GUI_ACTION_CLUE" &&
                    !Holding(m) && std::find(g_autoPerform.begin(), g_autoPerform.end(), m) ==
                                               g_autoPerform.end()) {
                    LOG("perform: also holding '%s'", q.spoken.c_str());
                    g_autoPerform.push_back(m);
                }
        }
    }
    if (g.kind == gesture::kLook) {  // a look-around view: the scan stops when anything but a look hint is drawn
        // As soon as it is shown, before its text is read (an unlabelled prompt is read 2.5 s later: the scan had
        // turned past it by then).
        g.found = [movie] {
            std::lock_guard lk(g_mu);
            for (auto& [m, q] : g_prompts)
                if (m != movie && q.visible && !q.ended && !IsLookHint(q)) return true;
            return false;
        };
        g.scanned = [](bool none) { speech::Say(text::Mod(none ? "look_scan_none" : "look_scan")); };
    }
    g.screenPos = [movie](float& x, float& y) {
        std::lock_guard lk(g_mu);
        auto it = g_prompts.find(movie);
        if (it == g_prompts.end() || !it->second.visible) return false;
        x = float(it->second.posX);
        y = float(it->second.posY);
        return true;
    };
    DWORD started = GetTickCount();
    const bool rmbHold = g.kind == gesture::kKey && g.key == "RMB" && g.behavior == gesture::kHold;
    auto doneAt = std::make_shared<DWORD>(0);
    auto fullAt = std::make_shared<DWORD>(0);  // progress full since (analysis-view close-ups)
    // A view held open by the right button stays as long as the player searches in it (05M Qr Code 02, 2026-11-28:
    // the 30 s cap let go while the assist was aiming at the second symbol); Backspace leaves it.
    if (rmbHold) g.maxHoldMs = 300000;
    auto finished = [movie, started, rmbHold, doneAt, fullAt] {
        // A hold of the right button that opened a screen-selection view (05M EXAMINAR on the graffiti: the symbol
        // search lasts only while it is held) is kept while the view is up; the analysis assist works inside it.
        if (rmbHold && analysis::SelectionView()) return analysis::LeaveRequested(started);
        // Its prompt ends the moment the view opens, a frame before the view's scan runs (2026-11-28: released after
        // 0.2 s, the view closed): after the prompt ends, wait 1.5 s for a view before letting go.
        if (rmbHold && *doneAt && GetTickCount() - *doneAt < 1500) return false;
        // Without a view the long hold (gesture maxHoldMs) is not wanted: the usual 30 s.
        if (rmbHold && GetTickCount() - started > 30000) return true;
        std::lock_guard lk(g_mu);
        // A right-button hold the game did not take (05M Qr Code 02, 2026-11-28: pressed as a walk was being stopped;
        // the prompt stayed up with no progress and no view): let go after 3 s; Enter presses it again.
        if (rmbHold && GetTickCount() - started > 3000) {
            auto it = g_prompts.find(movie);
            if (it != g_prompts.end() && it->second.visible && !it->second.ended && it->second.progress <= 0.001) {
                LOG("hold: right button not taken (no progress, no view); releasing");
                return true;
            }
        }
        bool done = [&] {
        auto it = g_prompts.find(movie);
        if (it == g_prompts.end() || it->second.ended) return true;
        if (!it->second.visible) {
            // The game re-shows an action in another slot while neighbouring prompts take turns: the action ends
            // when a slot showing it wins or loses, or when none shows it for more than a second.
            const std::string& line = it->second.spoken;
            DWORD hidden = std::max(it->second.hiddenAt, started);  // an old hide does not count (slot flicker)
            for (auto& [m, q] : g_prompts) {
                if (m == movie || q.spoken != line || line.empty()) continue;
                if (q.ended && q.shownAt >= started) return true;
                if (q.visible) return false;
                hidden = std::max(hidden, q.hiddenAt);
            }
            if (GetTickCount() - hidden > 1000) return true;
        }
        // Look-at hints never "win": the progress fills at once, then the timer runs to 1 while Q stays held and the
        // thought shows (03K pliers, 03C nameplate: ~2 s). Stop at the timer's end or after 4 s (Q blocks walking).
        if (IsLookHint(it->second)) return it->second.timer >= 0.95 || GetTickCount() - started > 4000;
        // Markus' clue hints (05M "COMPROBAR SÍMBOLO" / "SIGUIENTE GRAFITI, mantén Mayúsculas": the symbol or the next
        // graffiti shows while Shift is held) never end by themselves: Shift stayed held 30 s and blocked walking
        // (B ignored, 2026-11-28). Hold long enough to see it, then let go.
        if (it->second.key.rfind("$GUI_ACTION_CLUE", 0) == 0) return GetTickCount() - started > 3000;
        // A clue already analysed shows its close-up while held, full progress and no win (06CB victim, 2026-11-30:
        // Enter after 3 of 3 held the face 30 s, view stuck, nothing said). In an analysis view, 3 s full is seen.
        if (analysis::Active() && it->second.progress >= 0.999) {
            if (!*fullAt) *fullAt = GetTickCount();
            else if (GetTickCount() - *fullAt > 3000) {
                LOG("hold: full for 3 s in an analysis view; releasing");
                return true;
            }
        } else {
            *fullAt = 0;
        }
        return false;
        }();
        if (done && rmbHold && !*doneAt) {
            *doneAt = GetTickCount();
            return false;
        }
        return done;
    };
    // However the hold ends, its prompt slot is free again: the game reuses GLOBAL_ACTION_01 movies, and a stale mark
    // made the next prompt in that slot look already held (05M, 2026-11-28: Backspace closed the symbol view, and 30 s
    // later the dumpster's "hold the mouse down" in the same slot was not performed with MOVER).
    g.finished = [movie, finished] {
        bool done = finished();
        if (done) {
            std::lock_guard lk(g_mu);
            g_holdingAt.erase(movie);
        }
        return done;
    };
    // A look-around sweep still turning the camera would spoil the gesture's mouse motion: stop it first.
    if (g_sweeping.exchange(false)) LOG("perform: stopped the look-around sweep");
    gesture::Perform(std::move(g));
}

std::string PadButtonKeyName(const gfx::Value& self, int button) {
    // The tutorial draws pad button 7 (R1) with the camera-switch key, not the R1 binding (GLOBAL_TUTORIAL_01
    // KeyboardDisplay.pushItem -> getR1Binding = QDF_GetVariable(VARTYPE_INT, "iKeybinding_Switch_Cam"), lowercase b;
    // 02C: L Ctrl drawn, "E" spoken from iKeyBinding_R1, session 30).
    int code = button == 7 ? IntVariable(self, "iKeybinding_Switch_Cam") : 0;
    if (!code) code = BindingFor(self, button);
    std::string k = KeyLabelFor(code);
    if (k == "LMB" || k == "RMB" || k == "MMB") return text::Mod("key_enter");  // never the mouse: Enter does it
    return k;
}

std::string LabelFor(const std::string& rawKey) {
    std::string key = rawKey.size() > 1 && rawKey[0] == '$' ? rawKey.substr(1) : rawKey;
    {
        std::lock_guard lk(g_labelMu);
        LoadLabels();
        auto it = g_labels.find(key);
        if (it != g_labels.end()) return it->second;
    }
    std::string t = loc::Translate(key);  // the game's own label, in its language
    if (!t.empty()) return t;
    // Not resolved yet: "GUI_ACTION_TAKE_OBJECT" -> "take object"
    std::string k = key;
    for (const char* pre : {"GUI_ACTION_", "GUI_"})
        if (k.rfind(pre, 0) == 0) {
            k = k.substr(strlen(pre));
            break;
        }
    for (auto& c : k) c = c == '_' ? ' ' : char(tolower((unsigned char)c));
    return k;
}

void SetFocus(const std::string& key, const world::Vec3& pos, const std::string& name, bool place) {
    // A prompt with no engine name (01MB wheelchair "COGER"): its label names it ("Caminando hacia ." before).
    std::string label = name.empty() && !key.empty() ? LabelFor(key) : std::string();
    std::lock_guard lk(g_mu);
    g_focusIsPlace = place;
    g_focusName = name.empty() ? label : name;
    g_focusKey = key.size() > 1 && key[0] == '$' ? key.substr(1) : key;
    g_focusPos = pos;
    g_focusAt = GetTickCount();
    g_hasApproach = false;
    g_selected = nullptr;  // a new destination replaces an earlier F4 choice
    g_search = {};
    g_resume = {};
}

void SetApproach(const world::Vec3& pos) {
    std::lock_guard lk(g_mu);
    g_focusApproach = pos;
    g_hasApproach = true;
}

unsigned long AnnouncedAt() {
    std::lock_guard lk(g_mu);
    auto an = g_prompts.find(g_announced);
    if (!g_announced || an == g_prompts.end() || !an->second.visible || an->second.ended) return 0;
    return g_announcedAt;
}

unsigned long FocusTick() {
    std::lock_guard lk(g_mu);
    return g_focusAt;
}

void Init() {
    as3::On("DBHA_iinit", OnInit);
    as3::On("DBHA_ishow", OnShow);
    as3::On("DBHA_iupdate", OnUpdate);
    as3::On("DBHA_iprogress", OnProgress);
    as3::On("DBHA_trace", OnTrace);
    for (const char* e : {"istart", "iwin", "ilose", "ihide", "iclear"}) {
        std::string cb = std::string("DBHA_") + e;
        as3::On(cb, [e](void* m, const gfx::Value* a, unsigned n) { OnEvent(e, m, a, n); });
    }
    uiframe::On(Frame);
    autowalk::SetPathErrorHandler(OnPathError);
}

}  // namespace dbha::prompts
