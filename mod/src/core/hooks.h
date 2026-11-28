#pragma once
#include <cstdint>

// MinHook wrapper (template 9): every hook installation logs success or failure; a missing target disables one
// feature, never the mod.
namespace dbha::hooks {

bool Init();
bool Ready();  // MinHook initialized
uintptr_t Base();  // DetroitBecomeHuman.exe module base
bool Create(uintptr_t rva, void* detour, void** original, const char* name);
bool CreateAt(void* target, void* detour, void** original, const char* name);
bool EnableAll();

template <class F>
bool Install(uintptr_t rva, F detour, F* original, const char* name) {
    return Create(rva, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(original), name);
}

}  // namespace dbha::hooks
