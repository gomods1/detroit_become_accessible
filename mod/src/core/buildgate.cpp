// Build gate (template 9.2): hash the game exe on disk and compare with the builds whose addresses were verified.
// On an unknown build the mod installs no hooks and says so.
#include <windows.h>

#include <bcrypt.h>

#include <cstdio>
#include <string>
#include <vector>

#include "core/log.h"

namespace dbha::buildgate {
namespace {

const char* const kKnown[] = {
    // Steam, exe timestamp 1692212211, 57,986,328 bytes (recon 2026-11-24)
    "ecf52321921387e683904e089082d76b973326fc093af14e524056715519c1cf",
};

std::string Sha256File(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    std::string hex;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
        BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0) {
        std::vector<unsigned char> buf(1 << 20);
        DWORD got = 0;
        while (ReadFile(f, buf.data(), DWORD(buf.size()), &got, nullptr) && got) BCryptHashData(h, buf.data(), got, 0);
        unsigned char out[32];
        if (BCryptFinishHash(h, out, 32, 0) == 0) {
            char b[3];
            for (unsigned char c : out) snprintf(b, 3, "%02x", c), hex += b;
        }
    }
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(f);
    return hex;
}

}  // namespace

bool Check() {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    std::string h = Sha256File(p);
    for (auto* k : kKnown)
        if (h == k) {
            LOG("buildgate: known build %s", h.c_str());
            return true;
        }
    LOG("buildgate: UNKNOWN build %s (%s) - no hooks will be installed", h.c_str(), log::Utf8(p).c_str());
    return false;
}

}  // namespace dbha::buildgate
