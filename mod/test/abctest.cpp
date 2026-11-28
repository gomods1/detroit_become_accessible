// Offline test: patch the DoABC tag(s) of a .gfx/.swf (uncompressed GFX/FWS) and write the result.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
#include "game/abc.h"
using namespace dbha;
int main(int argc, char** argv) {
    std::ifstream f(argv[1], std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), {});
    if (d.size() < 8 || (memcmp(d.data(), "GFX", 3) && memcmp(d.data(), "FWS", 3))) { puts("not uncompressed gfx/swf"); return 1; }
    size_t p = 8;
    int nbits = d[p] >> 3; p += (5 + nbits * 4 + 7) / 8; p += 4;  // rect, rate, count
    std::vector<uint8_t> out(d.begin(), d.begin() + p);
    std::vector<abc::Injection> inj = {{"onFocus", "DBHA_focus", 0}};
    while (p + 2 <= d.size()) {
        uint16_t h = d[p] | (d[p + 1] << 8);
        uint32_t code = h >> 6, len = h & 0x3f; size_t hl = 2;
        if (len == 0x3f) { len = d[p + 2] | (d[p + 3] << 8) | (d[p + 4] << 16) | (uint32_t(d[p + 5]) << 24); hl = 6; }
        const uint8_t* body = d.data() + p + hl;
        if (code == 82) {
            size_t nameEnd = 4; while (body[nameEnd]) ++nameEnd; ++nameEnd;
            std::vector<uint8_t> patched;
            auto r = abc::Patch(body + nameEnd, len - nameEnd, inj, patched);
            printf("DoABC '%s' %u bytes: ok=%d patched=%d err=%s -> %zu bytes\n", (const char*)body + 4, len, r.ok, r.patchedMethods, r.error.c_str(), patched.size());
            uint32_t nl = uint32_t(nameEnd + patched.size());
            uint16_t nh = uint16_t((code << 6) | 0x3f); out.push_back(nh & 0xff); out.push_back(nh >> 8);
            for (int i = 0; i < 4; ++i) out.push_back((nl >> (8 * i)) & 0xff);
            out.insert(out.end(), body, body + nameEnd); out.insert(out.end(), patched.begin(), patched.end());
        } else out.insert(out.end(), d.begin() + p, d.begin() + p + hl + len);
        p += hl + len;
        if (code == 0) break;
    }
    uint32_t L = uint32_t(out.size()); for (int i = 0; i < 4; ++i) out[4 + i] = (L >> (8 * i)) & 0xff;
    std::ofstream(argv[2], std::ios::binary).write((const char*)out.data(), out.size());
    return 0;
}
