#include "core/hooks.h"

#include <windows.h>

#include <MinHook.h>

#include "core/log.h"

namespace dbha::hooks {

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

static volatile bool g_ready = false;

bool Init() {
    MH_STATUS s = MH_Initialize();
    LOG("hooks: MH_Initialize %s", MH_StatusToString(s));
    g_ready = s == MH_OK || s == MH_ERROR_ALREADY_INITIALIZED;
    return g_ready;
}

bool Ready() { return g_ready; }

bool Create(uintptr_t rva, void* detour, void** original, const char* name) {
    void* target = reinterpret_cast<void*>(Base() + rva);
    MH_STATUS s = MH_CreateHook(target, detour, original);
    LOG("hooks: %s at exe+%#llx: %s", name, (unsigned long long)rva, MH_StatusToString(s));
    return s == MH_OK;
}

bool CreateAt(void* target, void* detour, void** original, const char* name) {
    MH_STATUS s = MH_CreateHook(target, detour, original);
    LOG("hooks: %s at %p: %s", name, target, MH_StatusToString(s));
    return s == MH_OK;
}

bool EnableAll() {
    MH_STATUS s = MH_EnableHook(MH_ALL_HOOKS);
    LOG("hooks: enable all: %s", MH_StatusToString(s));
    return s == MH_OK;
}

}  // namespace dbha::hooks
