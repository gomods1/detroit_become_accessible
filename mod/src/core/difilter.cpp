#include "core/difilter.h"

#include <atomic>
#include <cstring>

#include "core/hooks.h"
#include "core/log.h"

namespace dbha::difilter {
namespace {

// DirectInput keyboard offsets are scan codes (DIK_*): Tab, Page Up, Page Down, B, M, F1, O.
constexpr unsigned char kReserved[] = {0x0f, 0xc9, 0xd1, 0x30, 0x32, 0x3b, 0x18};
std::atomic<bool> g_block{true};
bool (*g_gate)() = nullptr;  // false while a game menu is open: the game owns every key there
bool Blocking() { return g_block && (!g_gate || g_gate()); }
// Modal claim (a mod list such as F1 help is open): arrows, Home, End, Enter, numpad Enter and Escape are hidden
// too, menus included (the gate does not apply).
constexpr unsigned char kModal[] = {0xc8, 0xd0, 0xcb, 0xcd, 0xc7, 0xcf, 0x1c, 0x9c, 0x01};
std::atomic<bool> g_modal{false};
bool Modal(DWORD sc) {
    for (unsigned char r : kModal)
        if (r == sc) return true;
    return false;
}

struct DIDEVICEOBJECTDATA_ {
    DWORD dwOfs, dwData, dwTimeStamp, dwSequence;
    UINT_PTR uAppData;
};

using CreateDeviceFn = HRESULT(WINAPI*)(void* self, REFGUID guid, void** dev, void* outer);
using GetStateFn = HRESULT(WINAPI*)(void* self, DWORD cb, void* data);
using GetDataFn = HRESULT(WINAPI*)(void* self, DWORD cbObj, DIDEVICEOBJECTDATA_* rgdod, DWORD* inOut, DWORD flags);
CreateDeviceFn g_createDevice = nullptr;
GetStateFn g_getState = nullptr;
GetDataFn g_getData = nullptr;
std::atomic<bool> g_deviceHooked{false};
std::atomic<void*> g_keyboard{nullptr};  // the keyboard device (GUID_SysKeyboard); only its reads are filtered
void* g_pendingDi = nullptr;            // DirectInput8Create ran before MinHook was ready
constexpr GUID kSysKeyboard = {0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};

bool Reserved(DWORD sc) {
    for (unsigned char r : kReserved)
        if (r == sc) return true;
    return false;
}

HRESULT WINAPI GetStateDetour(void* self, DWORD cb, void* data) {
    HRESULT hr = g_getState(self, cb, data);
    const bool block = Blocking(), modal = g_modal;
    if (SUCCEEDED(hr) && cb == 256 && data && self == g_keyboard && (block || modal)) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            LOG("difilter: the game reads the keyboard with GetDeviceState");
        }
        auto* keys = static_cast<unsigned char*>(data);
        if (block)
            for (unsigned char r : kReserved) keys[r] = 0;
        if (modal)
            for (unsigned char r : kModal) keys[r] = 0;
    }
    return hr;
}

HRESULT WINAPI GetDataDetour(void* self, DWORD cbObj, DIDEVICEOBJECTDATA_* rgdod, DWORD* inOut, DWORD flags) {
    HRESULT hr = g_getData(self, cbObj, rgdod, inOut, flags);
    const bool block = Blocking(), modal = g_modal;
    if (SUCCEEDED(hr) && rgdod && inOut && *inOut && self == g_keyboard && (block || modal) && cbObj >= sizeof(DWORD) * 2) {
        DWORD n = *inOut, w = 0;
        auto* base = reinterpret_cast<unsigned char*>(rgdod);
        for (DWORD i = 0; i < n; ++i) {
            auto* e = reinterpret_cast<DIDEVICEOBJECTDATA_*>(base + i * cbObj);
            if ((block && Reserved(e->dwOfs)) || (modal && Modal(e->dwOfs))) continue;
            if (w != i) memmove(base + w * cbObj, e, cbObj);
            ++w;
        }
        *inOut = w;
    }
    return hr;
}

HRESULT WINAPI CreateDeviceDetour(void* self, REFGUID guid, void** dev, void* outer) {
    HRESULT hr = g_createDevice(self, guid, dev, outer);
    if (SUCCEEDED(hr) && dev && *dev && IsEqualGUID(guid, kSysKeyboard)) {
        g_keyboard = *dev;
        LOG("difilter: keyboard device %p", *dev);
    }
    if (SUCCEEDED(hr) && dev && *dev && !g_deviceHooked.exchange(true)) {
        void** vt = *static_cast<void***>(*dev);  // IDirectInputDevice8: 9 GetDeviceState, 10 GetDeviceData
        bool a = hooks::CreateAt(vt[9], reinterpret_cast<void*>(GetStateDetour), reinterpret_cast<void**>(&g_getState),
                                 "IDirectInputDevice8::GetDeviceState");
        bool b = hooks::CreateAt(vt[10], reinterpret_cast<void*>(GetDataDetour), reinterpret_cast<void**>(&g_getData),
                                 "IDirectInputDevice8::GetDeviceData");
        if (a || b) hooks::EnableAll();
    }
    return hr;
}

}  // namespace

void OnCreated(void* di) {
    static std::atomic<bool> done{false};
    if (!di || done) return;
    if (!hooks::Ready()) {  // the mod thread retries after hooks::Init
        g_pendingDi = di;
        return;
    }
    done = true;
    void** vt = *static_cast<void***>(di);  // IDirectInput8: 3 CreateDevice
    if (hooks::CreateAt(vt[3], reinterpret_cast<void*>(CreateDeviceDetour), reinterpret_cast<void**>(&g_createDevice),
                        "IDirectInput8::CreateDevice"))
        hooks::EnableAll();
}

void SetGate(bool (*gate)()) { g_gate = gate; }

void Retry() {
    if (g_pendingDi) OnCreated(g_pendingDi);
}

bool IsReserved(int scan) {  // gesture scan (0x100 = extended) -> DIK code (extended keys have bit 7 set)
    DWORD dik = (scan & 0x100) ? DWORD((scan & 0x7f) | 0x80) : DWORD(scan & 0xff);
    return Reserved(dik);
}

std::atomic<DWORD> g_injectUntil{0};
void SetBlocking(bool on) {
    g_block = on;
    if (!on) g_injectUntil = GetTickCount() + 2000;          // the mod's own press of a reserved key is not a command
    else g_injectUntil = GetTickCount() + 250;               // until its key-up has been seen
}
// While blocking is off (a gesture holds a reserved key, however long) and 250 ms after (01C reconstruction,
// 2026-12-01: a 2 s hold of the game's Tab outlasted the old 2 s window and the mod's key repeat took it as Tab).
bool Injecting() { return !g_block || GetTickCount() < g_injectUntil; }

void SetModal(bool on) {
    if (g_modal.exchange(on) != on) LOG("difilter: modal claim %s", on ? "on" : "off");
}

}  // namespace dbha::difilter
