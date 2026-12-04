#include "features/settings.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <cstring>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "core/log.h"
#include "core/text.h"
#include "features/assists.h"
#include "game/as3bridge.h"
#include "game/gfx.h"
#include "game/uiframe.h"

namespace dbha::settings {
namespace {

constexpr int kPageId = 14;  // see settings.h
constexpr int kMainPageId = 0;
constexpr const char* kVarPrefix = "dbh_";

struct Choice {
    int value;
    const char* labelKey;
};
struct Setting {
    const char* key;       // settings.txt key; the control's variableName is "dbh_<key>"
    const char* labelKey;  // mod strings
    const char* helpKey;
    std::vector<Choice> choices;
    int def;
    void (*apply)(int);
    int value;
};

void ApplyTimed(int v) { assists::SetTimeFactor(v <= 10 ? 1.0f : v / 10.0f); }
void ApplyInvest(int v) { assists::SetInvestigationMinutes(v); }

std::vector<Setting>& All() {
    static std::vector<Setting> s = {
        {"timed_actions", "set_timed", "set_timed_help",
         {{10, "set_off"}, {15, "set_times_15"}, {20, "set_times_2"}, {30, "set_times_3"}}, 10, ApplyTimed, 10},
        {"investigation_time", "set_invest", "set_invest_help",
         {{0, "set_off"}, {5, "set_minutes_5"}, {10, "set_minutes_10"}, {20, "set_minutes_20"}}, 0, ApplyInvest, 0},
    };
    return s;
}

std::mutex g_mu;  // All()[i].value: AS3 handlers (UI thread) and Init

std::wstring FilePath() { return log::Dir() + L"settings.txt"; }

void Save() {
    std::string out = "# Detroit Access settings. Change them in the game: Options, Detroit Access.\n";
    {
        std::lock_guard lk(g_mu);
        for (auto& s : All()) out += std::string(s.key) + "=" + std::to_string(s.value) + "\n";
    }
    FILE* f = _wfopen(FilePath().c_str(), L"wb");
    if (!f) {
        LOG("settings: cannot write settings.txt");
        return;
    }
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
}

bool Valid(const Setting& s, int v) {
    for (auto& c : s.choices)
        if (c.value == v) return true;
    return false;
}

void Load() {
    FILE* f = _wfopen(FilePath().c_str(), L"rb");
    if (f) {
        char line[256];
        while (fgets(line, sizeof line, f)) {
            std::string l = line;
            while (!l.empty() && (unsigned char)l.back() <= ' ') l.pop_back();
            if (l.empty() || l[0] == '#') continue;
            size_t eq = l.find('=');
            if (eq == std::string::npos) continue;
            std::string k = l.substr(0, eq);
            int v = atoi(l.c_str() + eq + 1);
            bool known = false;
            for (auto& s : All()) {
                if (k != s.key) continue;
                known = true;
                if (Valid(s, v)) s.value = v;
                else LOG("settings: %s=%s is not a valid value; default %d", k.c_str(), l.c_str() + eq + 1, s.def);
            }
            if (!known) LOG("settings: unknown key '%s' ignored", k.c_str());
        }
        fclose(f);
    }
    for (auto& s : All()) {
        LOG("settings: %s = %d", s.key, s.value);
        s.apply(s.value);
    }
}

// What has been built in which options movie (a movie address is reused after a destruction: generation).
std::set<std::tuple<void*, uint32_t, int>> g_done;
bool Once(void* movie, int what) {
    return g_done.insert({movie, uiframe::Generation(movie), what}).second;
}

int Int(gfx::Value& r, int dflt) { return int(gfx::ToNumber(r, dflt)); }

// The Vector.<MenuChoiceData> a choice list needs. The mod cannot name a typed Vector for CreateObject reliably, so it
// takes the type from a game object: a MenuCheckBox builds one of its own in its constructor, and the
// _changeChoice call it makes there hands the mod that vector (OnChoice); slice(0, 0) gives an empty one.
gfx::Value* g_grabVector = nullptr;  // set while a MenuCheckBox is being built for its vector

bool MakeChoiceVector(void* movie, gfx::Value* out) {
    gfx::Value args[5];
    args[0].SetString("");
    args[1].SetString("a");
    args[2].SetString("b");
    args[3].SetString("");
    args[4].SetString("");
    gfx::Value grabbed, box;
    g_grabVector = &grabbed;
    bool made = gfx::CreateObject(movie, "comLib.QD_LIB_COMPONENTS.MENU.MenuCheckBox", &box, args, 5);
    g_grabVector = nullptr;
    if (!made || !gfx::IsObject(grabbed)) {
        LOG("settings: no choice vector (checkbox %d)", made);
        return false;
    }
    gfx::Value sl[2];
    sl[0].SetInt(0);
    sl[1].SetInt(0);
    return gfx::Invoke(grabbed, "slice", out, sl, 2) && gfx::IsObject(*out);
}

// MENU_OPTIONS_01.QDF_onShow(vars): [this, vars, _menu] (the player opens Options)
void OnOptionsInit(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 3 || !gfx::IsObject(a[2])) return;
    if (!Once(movie, 0)) return;
    std::string title = text::Mod("settings_title");
    gfx::Value args[3];
    args[0].SetInt(kPageId);
    args[1].SetString(title.c_str());
    args[2].SetInt(kMainPageId);
    gfx::Value page, r;
    if (!gfx::CreateObject(movie, "comData.menu_options_01.pages.MenuOptionsPage", &page, args, 3)) return;
    bool ok = gfx::Invoke(a[2], "addPage", &r, &page, 1);
    LOG("settings: options page %d added (%d)", kPageId, ok);
    // Its controls: setInitVars hands the mod the page's protected _list and _container (OnPageInit).
    gfx::Value vars;
    if (gfx::CreateObject(movie, "Object", &vars)) gfx::Invoke(page, "setInitVars", &r, &vars, 1);
}

// MenuMainOptions.show: [this, _list, _menuButtons, _onButtonValidate] (inside QDF_onShow, after OnOptionsInit;
// again each time the main list comes back: once per movie)
void OnMainPage(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 4 || !gfx::IsObject(a[1]) || !gfx::IsObject(a[2]) || !gfx::IsObject(a[3])) return;
    if (!Once(movie, 1)) return;
    std::string label = text::Mod("settings_title");
    gfx::Value args[3];
    args[0].SetString(label.c_str());
    args[1].SetInt(20);
    args[2].SetInt(300 - 3);  // MenuComponent.BASE_WIDTH - 3, as the game's own buttons
    gfx::Value bt, r;
    if (!gfx::CreateObject(movie, "comLib.QD_LIB_COMPONENTS.MENU.MenuButton_v2", &bt, args, 3)) return;
    gfx::Value id;
    id.SetInt(kPageId);
    gfx::SetMember(bt, "targetID", id);
    gfx::Value ev[2];
    ev[0].SetString("MenuComponent.Validate");  // MenuComponent.VALIDATE
    ev[1].CopyFrom(a[3]);
    bool l = gfx::Invoke(bt, "addEventListener", &r, ev, 2);
    bool p = gfx::Invoke(a[2], "push", &r, &bt, 1);
    bool c = gfx::Invoke(a[1], "addComponent", &r, &bt, 1);
    LOG("settings: main list button added (listener %d, push %d, list %d)", l, p, c);
}

// MenuOptionsPage.setInitVars: [this, _list, _container]
void OnPageInit(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 3 || !gfx::IsObject(a[0]) || !gfx::IsObject(a[1]) || !gfx::IsObject(a[2])) return;
    gfx::Value r;
    if (!gfx::Invoke(a[0], "getID", &r) || Int(r, -1) != kPageId) return;
    if (!Once(movie, 2)) return;
    std::vector<Setting> copy;
    {
        std::lock_guard lk(g_mu);
        copy = All();
    }
    double y = 0;
    for (auto& s : copy) {
        gfx::Value vec;
        if (!MakeChoiceVector(movie, &vec)) return;
        int sel = 0;
        for (size_t i = 0; i < s.choices.size(); ++i) {
            std::string lab = text::Mod(s.choices[i].labelKey);
            gfx::Value ca[2], item, pr;
            ca[0].SetString(lab.c_str());
            ca[1].SetInt(s.choices[i].value);
            if (!gfx::CreateObject(movie, "comLib.QD_LIB_COMPONENTS.MENU.MenuChoiceData", &item, ca, 2)) return;
            gfx::Invoke(vec, "push", &pr, &item, 1);
            if (s.choices[i].value == s.value) sel = int(i);
        }
        std::string label = text::Mod(s.labelKey);
        std::string var = std::string(kVarPrefix) + s.key;
        gfx::Value la[8];
        la[0].SetString(label.c_str());
        la[1].CopyFrom(vec);
        la[2].SetString("");  // engine event: none (the control is not wired to the page's engine events)
        la[3].SetString(var.c_str());
        la[4].SetInt(sel);
        la[5].SetInt(140);
        la[6].SetInt(20);
        la[7].SetInt(512);  // as the Difficulty page's list
        gfx::Value comp;
        if (!gfx::CreateObject(movie, "comLib.QD_LIB_COMPONENTS.MENU.MenuChoicesList_v2", &comp, la, 8)) return;
        bool added = gfx::Invoke(a[1], "addComponent", &r, &comp, 1);
        LOG("settings: control %s added (%d), choice %d", var.c_str(), added, sel);
        gfx::Value cy;
        if (gfx::GetMember(comp, "y", &cy)) y = gfx::ToNumber(cy, 0);
    }
    // The settings' help, drawn like the Difficulty page's description (one text for the page: each setting's help
    // in turn).
    if (copy.empty()) return;
    std::string help;
    for (auto& s : copy) help += (help.empty() ? "" : " ") + text::Mod(s.helpKey);
    gfx::Value w, desc;
    w.SetInt(960);
    if (!gfx::CreateObject(movie, "comLib.QD_LIB_COMPONENTS.SimpleQDText", &desc, &w, 1)) return;
    gfx::Value v;
    v.SetInt(0);  // QDText.FONT_NORMAL
    gfx::Invoke(desc, "setFont", &r, &v, 1);
    v.SetInt(24);
    gfx::Invoke(desc, "setSize", &r, &v, 1);
    v.SetNumber(2370355);  // QDColor.MENU_BLUE
    gfx::Invoke(desc, "setColor", &r, &v, 1);
    v.SetString(help.c_str());
    gfx::Invoke(desc, "setText", &r, &v, 1);
    gfx::Invoke(a[2], "addChild", &r, &desc, 1);
    v.SetNumber(580);
    gfx::SetMember(desc, "x", v);
    v.SetNumber(y + 70);
    gfx::SetMember(desc, "y", v);
}

// MenuChoicesList_v2._changeChoice(index): [this, index, _data]
void OnChoice(void* movie, const gfx::Value* a, unsigned n) {
    if (n < 3) return;
    if (g_grabVector) {
        if (gfx::IsObject(a[2]) && !gfx::IsObject(*g_grabVector)) g_grabVector->CopyFrom(a[2]);
        return;
    }
    if (!gfx::IsObject(a[0])) return;
    std::string var = gfx::GetString(a[0], "variableName");
    if (var.rfind(kVarPrefix, 0) != 0) return;
    int idx = int(gfx::ToNumber(a[1], -1));
    std::string key = var.substr(strlen(kVarPrefix));
    bool changed = false;
    {
        std::lock_guard lk(g_mu);
        for (auto& s : All()) {
            if (key != s.key || idx < 0 || idx >= int(s.choices.size())) continue;
            int v = s.choices[size_t(idx)].value;
            if (v == s.value) break;
            s.value = v;
            s.apply(v);
            changed = true;
            LOG("settings: %s -> %d", s.key, v);
        }
    }
    if (changed) Save();
}

}  // namespace

void Init() {
    Load();
    as3::On("DBHA_optinit", OnOptionsInit);
    as3::On("DBHA_optmain", OnMainPage);
    as3::On("DBHA_optpage", OnPageInit);
    as3::On("DBHA_choice", OnChoice);
}

}  // namespace dbha::settings
