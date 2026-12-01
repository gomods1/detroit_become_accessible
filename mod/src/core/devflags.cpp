#include "core/devflags.h"

#include <cstdio>
#include <set>
#include <string>

#include "core/log.h"

namespace dbha::devflags {
namespace {
std::set<std::string> g_flags;
}

void Load() {
#ifdef DBHA_DEV  // release build: no development flags
    FILE* f = _wfopen((log::Dir() + L"dev_flags.txt").c_str(), L"rb");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof line, f)) {
        std::string s = line;
        while (!s.empty() && (unsigned char)s.back() <= ' ') s.pop_back();
        if (!s.empty() && s[0] != '#') g_flags.insert(s);
    }
    fclose(f);
    for (auto& s : g_flags) LOG("devflags: %s", s.c_str());
#endif
}

bool On(const char* name) { return g_flags.count(name) != 0; }

}  // namespace dbha::devflags
