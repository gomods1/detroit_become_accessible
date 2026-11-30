#include "core/history.h"

#include <deque>
#include <mutex>

#include "core/speech.h"
#include "core/text.h"

namespace dbha::history {
namespace {

std::mutex g_mu;
std::deque<std::string> g_buf[kCount];
int g_pos[kCount] = {-1, -1, -1, -1};  // -1 = at the newest line
int g_cur = kEvents;
constexpr size_t kMax = 300;

const char* NameKey(int b) {
    return b == kSubtitles      ? "buf_subtitles"
           : b == kDescriptions ? "buf_descriptions"
           : b == kObjectives   ? "buf_objectives"
                                : "buf_events";
}

}  // namespace

void Add(Buffer b, const std::string& line) {
    if (line.empty()) return;
    std::lock_guard lk(g_mu);
    auto& d = g_buf[b];
    if (!d.empty() && d.back() == line) return;
    d.push_back(line);
    if (d.size() > kMax) d.pop_front();
    g_pos[b] = -1;
}

std::string Last(Buffer b) {
    std::lock_guard lk(g_mu);
    return g_buf[b].empty() ? std::string() : g_buf[b].back();
}

void Move(int delta) {
    std::string out;
    {
        std::lock_guard lk(g_mu);
        auto& d = g_buf[g_cur];
        if (d.empty()) {
            out = text::Mod("buf_empty");
        } else {
            int n = int(d.size());
            int p = g_pos[g_cur] < 0 ? n - 1 : g_pos[g_cur];
            if (g_pos[g_cur] >= 0 || delta > 0) p += delta;  // the first "previous" reads the newest line
            if (p < 0) p = 0;
            if (p >= n) p = n - 1;
            g_pos[g_cur] = p;
            out = d[p];
        }
    }
    speech::Say(out);
}

void NextBuffer(int delta) {
    std::string out;
    {
        std::lock_guard lk(g_mu);
        g_cur = ((g_cur + delta) % kCount + kCount) % kCount;
        g_pos[g_cur] = -1;
        out = text::Mod(NameKey(g_cur));
        if (!g_buf[g_cur].empty()) out += ". " + g_buf[g_cur].back();
    }
    speech::Say(out);
}

}  // namespace dbha::history
