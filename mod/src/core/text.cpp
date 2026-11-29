#include "core/text.h"

#include <windows.h>

#include <cstring>
#include <fstream>
#include <map>
#include <regex>
#include <set>

#include "core/log.h"

namespace dbha::text {
namespace {

std::string g_lang = "ENG";
std::map<std::string, std::string> g_table;
std::set<std::string> g_warned;

// Built-in English fallback. The translations live in lang\<CODE>.txt; tools/validate_lang.py checks that every
// language file has every key (a release never ships with missing keys: template rule 19).
const std::map<std::string, std::string> kEnglish = {
    {"loaded", "Detroit Access loaded."},
    {"unsupported", "Detroit Access: this game version is not supported. The mod is inactive."},
    // interaction / QTE prompts
    {"dir_0", "up"}, {"dir_1", "up right"}, {"dir_2", "right"}, {"dir_3", "down right"},
    {"dir_4", "down"}, {"dir_5", "down left"}, {"dir_6", "left"}, {"dir_7", "up left"},
    {"in_mouse_dir", "mouse {1}"},
    {"in_keys_dir", "movement keys {1}"},
    {"in_mouse_rotate_cw", "turn the mouse clockwise"},
    {"in_mouse_rotate_ccw", "turn the mouse counterclockwise"},
    {"in_gyro", "hold both mouse buttons and move the mouse quickly {1}"},
    {"in_button", "{1}"},
    {"in_hold", "hold {1}"},
    {"in_mash", "press {1} repeatedly"},
    {"in_wiggle_mouse", "shake the mouse left and right"},
    {"in_wiggle_keys", "alternate the movement keys quickly"},
    {"in_unknown", "unknown input"},
    {"in_look", "look {1}"},
    {"in_look_hold", "hold {1} to look"},
    {"tuto_keys_move", "Keys W, A, S, D."},
    {"in_lmb", "left mouse button"}, {"in_rmb", "right mouse button"},
    {"prompt_failed", "failed"},
    {"prompt_gone", "That action is no longer shown."},
    {"prompt_approach", "Not in reach; approaching. Press Enter again on arrival."},
    {"distance_m", "{1} meters"}, {"distance_m_1", "{1} meter"}, {"n_of_m", "{1} of {2}"},
    {"no_prompts", "No interactions in sight."},
    {"no_player", "Player position unknown."},
    {"scan_empty", "Nothing nearby."},
    {"walk_to", "Walking to {1}."}, {"walk_arrived", "Arrived."}, {"walk_cancelled", "Walk cancelled."},
    {"walk_failed", "Cannot walk now."}, {"walk_unreachable", "No path there."}, {"walk_stuck", "Stuck."},
    {"walk_short", "Stopped {1} meters away."},
    {"walk_steer", "No path; walking straight."},
    {"analysis_start", "Analysis: {1} clues. Enter analyses the next one."},
    {"analysis_start_1", "Analysis: 1 clue. Enter analyses it."},
    {"analysis_none", "No clue left to analyse here."},
    {"gps_destination", "GPS destination {1}"},
    {"help_keys",
     "Detroit Access keys. Enter: perform the current prompt, or analyse the next clue. F5: current choices or visible "
     "prompts. F6: nearby things; Shift F6: next category, places, people, objects. F7, Shift F7: next, previous "
     "item. F8: walk to it; F8 again or a movement key stops. F9: turn the camera toward it. F2, F3: previous, next "
     "message; Shift F2: messages or subtitles. F1: this help."},
    {"cat_places", "Places"}, {"cat_people", "People"}, {"cat_objects", "Objects"},
    {"buf_events", "Messages"}, {"buf_subtitles", "Subtitles"}, {"buf_empty", "Empty."},
    {"choice_timed", "Timed."}, {"choice_timed_default", "Timed; default: {1}."}, {"choice_picked", "Chosen: {1}."},
    {"rel_0", "ahead"}, {"rel_1", "ahead right"}, {"rel_2", "right"}, {"rel_3", "behind right"},
    {"rel_4", "behind"}, {"rel_5", "behind left"}, {"rel_6", "left"}, {"rel_7", "ahead left"},
    {"side_left", "to the left"}, {"side_slight_left", "slightly left"}, {"side_ahead", "ahead"},
    {"side_slight_right", "slightly right"}, {"side_right", "to the right"},
};

std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

}  // namespace

void LoadLanguage(const std::string& code) {
    g_lang = code;
    g_table.clear();
    std::ifstream f(log::Dir() + L"lang\\" + log::Wide(code) + L".txt", std::ios::binary);
    if (!f) {
        LOG("text: no lang file for %s, using English", code.c_str());
        return;
    }
    std::string line;
    int n = 0;
    while (std::getline(f, line)) {
        if (n == 0 && line.size() >= 3 && (unsigned char)line[0] == 0xEF) line = line.substr(3);  // BOM
        line = Trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        g_table[Trim(line.substr(0, eq))] = Trim(line.substr(eq + 1));
        ++n;
    }
    LOG("text: language %s, %d strings", code.c_str(), n);
}

const std::string& Language() { return g_lang; }

std::string Mod(const char* key) {
    auto it = g_table.find(key);
    if (it != g_table.end()) return it->second;
    if (g_warned.insert(key).second && g_lang != "ENG") LOG("text: missing key '%s' in %s", key, g_lang.c_str());
    auto e = kEnglish.find(key);
    return e != kEnglish.end() ? e->second : std::string(key);
}

bool Has(const std::string& key) { return g_table.count(key) || kEnglish.count(key); }

std::string Format(const char* key, const std::string& a1, const std::string& a2, const std::string& a3) {
    std::string s = Mod(key);
    auto rep = [&](const char* ph, const std::string& v) {
        for (size_t p = s.find(ph); p != std::string::npos; p = s.find(ph, p + v.size())) s.replace(p, 3, v);
    };
    rep("{1}", a1);
    rep("{2}", a2);
    rep("{3}", a3);
    return s;
}

// CLDR plural category of n in the current language, for the variants "<key>_one/_two/_few/_many" (only the
// languages whose numerals need them: Slavic, Arabic). "" = the base key.
static const char* PluralCategory(int n) {
    const std::string& l = g_lang;
    int m10 = n % 10, m100 = n % 100;
    if (l == "RUS" || l == "CRO") {
        if (m10 == 1 && m100 != 11) return "one";
        if (m10 >= 2 && m10 <= 4 && (m100 < 12 || m100 > 14)) return "few";
        return l == "RUS" ? "many" : "";
    }
    if (l == "POL") {
        if (n == 1) return "one";
        if (m10 >= 2 && m10 <= 4 && (m100 < 12 || m100 > 14)) return "few";
        return "many";
    }
    if (l == "CZE") {
        if (n == 1) return "one";
        if (n >= 2 && n <= 4) return "few";
        return "";
    }
    if (l == "ARA") {
        if (n == 0) return "zero";
        if (n == 1) return "one";
        if (n == 2) return "two";
        if (m100 >= 3 && m100 <= 10) return "few";
        if (m100 >= 11) return "many";
        return "";
    }
    return "";
}

std::string Plural(const char* key, int n, const std::string& a2) {
    std::string one = std::string(key) + "_1";
    if (n == 1 && (g_table.count(one) || kEnglish.count(one))) return Format(one.c_str(), std::to_string(n), a2);
    const char* cat = PluralCategory(n);
    if (*cat) {
        std::string k = std::string(key) + "_" + cat;
        if (g_table.count(k)) return Format(k.c_str(), std::to_string(n), a2);
    }
    return Format(key, std::to_string(n), a2);
}

std::string NofM(int i, int n) { return Format("n_of_m", std::to_string(i), std::to_string(n)); }

#include "core/langdetect.inc"

std::string DetectFromMenuLabels(const std::vector<std::string>& labels) {
    auto trim = [](std::string t) {
        while (!t.empty() && (unsigned char)t.back() <= ' ') t.pop_back();
        size_t a = 0;
        while (a < t.size() && (unsigned char)t[a] <= ' ') ++a;
        return t.substr(a);
    };
    int best = 0;
    std::vector<const char*> winners;
    for (auto& L : kLangLabels) {
        int score = 0;
        for (auto& raw : labels) {
            std::string t = trim(raw);
            for (const char* l : L.labels)
                if (*l && t == l) ++score;
        }
        if (score > best) {
            best = score;
            winners.assign(1, L.code);
        } else if (score == best && score > 0) {
            winners.push_back(L.code);
        }
    }
    if (winners.empty()) return {};
    for (const char* w : winners)
        if (g_lang == w) return g_lang;  // ambiguous but compatible with the current choice
    std::string code = winners[0];
    LOG("text: game language detected as %s (score %d, %zu candidates)", code.c_str(), best, winners.size());
    LoadLanguage(code);
    return code;
}

std::string GuessLanguageFromWindows() {
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
        case LANG_FRENCH: return "FRE";
        case LANG_GERMAN: return "GER";
        case LANG_ITALIAN: return "ITA";
        case LANG_SPANISH: return SUBLANGID(GetUserDefaultUILanguage()) == SUBLANG_SPANISH_MEXICAN ? "MEX" : "SPA";
        case LANG_DUTCH: return "DUT";
        case LANG_PORTUGUESE:
            return SUBLANGID(GetUserDefaultUILanguage()) == SUBLANG_PORTUGUESE_BRAZILIAN ? "BRA" : "POR";
        case LANG_SWEDISH: return "SWE";
        case LANG_DANISH: return "DAN";
        case LANG_NORWEGIAN: return "NOR";
        case LANG_FINNISH: return "FIN";
        case LANG_RUSSIAN: return "RUS";
        case LANG_POLISH: return "POL";
        case LANG_JAPANESE: return "JPN";
        case LANG_KOREAN: return "KOR";
        case LANG_CHINESE: return SUBLANGID(GetUserDefaultUILanguage()) == SUBLANG_CHINESE_SIMPLIFIED ? "SCH" : "CHI";
        case LANG_GREEK: return "GRE";
        case LANG_CZECH: return "CZE";
        case LANG_HUNGARIAN: return "HUN";
        case LANG_CROATIAN: return "CRO";
        case LANG_TURKISH: return "TUR";
        case LANG_ARABIC: return "ARA";
        default: return "ENG";
    }
}

std::string DevName(const std::string& raw) {
    std::string n = raw;
    auto drop = [&n](const char* pre, bool needUpper) {
        size_t k = strlen(pre);
        if (n.size() > k + 1 && n.compare(0, k, pre) == 0 && (!needUpper || isupper((unsigned char)n[k])))
            n = n.substr(k);
    };
    drop("sl", true);
    // Object / locator / zone prefixes seen in 03C: "obHankPhone", "oTalkToHank", "zStudioPlaceCarl".
    drop("ob", true);
    drop("o", true);
    drop("z", true);
    // 04K motel locators: "MRunningBath", "MBed", "MWindow" (M + a capitalised word; "MTV", "MPPrisoner" stay).
    if (n.size() > 3 && n[0] == 'M' && isupper((unsigned char)n[1]) && islower((unsigned char)n[2])) n = n.substr(1);
    drop("A3D", false);
    for (const char* pre : {"RDC", "1F", "2F", "0F"}) drop(pre, true);
    std::string out;
    for (size_t i = 0; i < n.size(); ++i) {
        char c = n[i], p = i ? n[i - 1] : 0;
        bool brk = i && ((isupper((unsigned char)c) && islower((unsigned char)p)) ||
                         (isdigit((unsigned char)c) && isalpha((unsigned char)p)));
        if (c == '_') c = ' ';
        if (brk && !out.empty() && out.back() != ' ') out += ' ';
        out += c;
    }
    return out;
}

std::string Clean(const std::string& in) {
    // Markup seen in the game's string tables (FORMATS.md).
    static const std::regex kBraces(R"(\{(S|B[^}]*|\*TC:[^}]*|\*[0-9]*)\})");
    static const std::regex kBreak(R"(<Q(D)?_BR>|<BR>)");
    static const std::regex kTags(R"(<[^>]*>)");
    static const std::regex kSpace(R"([\s\x01-\x1f]+)");
    static const std::regex kBracketDot(R"(\[[\s.]*\])");  // "[.]" placeholder after some objectives
    // Choice labels carry a developer hint after "/info/" ("¿BAÑO?/info/HOW ABOUT A BATH?", English in every
    // language; 299 strings): the game shows only the label.
    std::string s = in;
    if (size_t info = s.find("/info/"); info != std::string::npos) s.erase(info);
    s = std::regex_replace(s, kBraces, " ");
    s = std::regex_replace(s, kBracketDot, " ");
    s = std::regex_replace(s, kBreak, ". ");
    s = std::regex_replace(s, kTags, " ");
    s = std::regex_replace(s, kSpace, " ");
    s = Trim(s);
    // ". ." / ". ," leftovers from <QD_BR> next to punctuation
    static const std::regex kDots(R"(\s*\.\s*([.,!?;:]))");
    s = std::regex_replace(s, kDots, "$1");
    return s;
}

}  // namespace dbha::text
