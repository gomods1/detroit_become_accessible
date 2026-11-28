// Detroit Access: screen reader accessibility mod for Detroit: Become Human (x64, Steam).
// Loaded by the game as dinput8.dll (proxy) from the game folder; the rest of the mod lives in <game>\dbh_access\.
#include <windows.h>
#include <unknwn.h>

#include <atomic>
#include <mutex>
#include <string>

#include "core/hooks.h"
#include "core/input.h"
#include "core/devflags.h"
#include "core/log.h"
#include "core/speech.h"
#include "core/text.h"
#include "mod.h"

using namespace dbha;

#include "core/crash.h"
#include "core/difilter.h"
namespace dbha::buildgate { bool Check(); }

static HMODULE g_self = nullptr;
static std::atomic<bool> g_quit{false};

static std::wstring ModuleDir(HMODULE m) {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(m, buf, MAX_PATH);
    std::wstring s(buf);
    return s.substr(0, s.find_last_of(L"\\/") + 1);
}

// ---- dinput8 proxy: forward every export of the system DLL (template pitfall: forward them all).
static HMODULE RealDinput8() {
    static HMODULE m = [] {
        wchar_t sys[MAX_PATH];
        GetSystemDirectoryW(sys, MAX_PATH);
        return LoadLibraryW((std::wstring(sys) + L"\\dinput8.dll").c_str());
    }();
    return m;
}
template <class F>
static F Real(const char* name) {
    HMODULE m = RealDinput8();
    return m ? reinterpret_cast<F>(GetProcAddress(m, name)) : nullptr;
}

extern "C" {
HRESULT WINAPI Proxy_DirectInput8Create(HINSTANCE inst, DWORD version, REFIID riid, LPVOID* out, IUnknown* outer) {
    static auto f = Real<HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, IUnknown*)>("DirectInput8Create");
    HRESULT hr = f ? f(inst, version, riid, out, outer) : E_FAIL;
    if (SUCCEEDED(hr) && out && *out) dbha::difilter::OnCreated(*out);
    return hr;
}
HRESULT WINAPI Proxy_DllCanUnloadNow() {
    static auto f = Real<HRESULT(WINAPI*)()>("DllCanUnloadNow");
    return f ? f() : S_FALSE;
}
HRESULT WINAPI Proxy_DllGetClassObject(REFCLSID c, REFIID i, LPVOID* o) {
    static auto f = Real<HRESULT(WINAPI*)(REFCLSID, REFIID, LPVOID*)>("DllGetClassObject");
    return f ? f(c, i, o) : E_FAIL;
}
HRESULT WINAPI Proxy_DllRegisterServer() {
    static auto f = Real<HRESULT(WINAPI*)()>("DllRegisterServer");
    return f ? f() : E_FAIL;
}
HRESULT WINAPI Proxy_DllUnregisterServer() {
    static auto f = Real<HRESULT(WINAPI*)()>("DllUnregisterServer");
    return f ? f() : E_FAIL;
}
LPCVOID WINAPI Proxy_GetdfDIJoystick() {
    static auto f = Real<LPCVOID(WINAPI*)()>("GetdfDIJoystick");
    return f ? f() : nullptr;
}
}

// The mod's own thread: startup, then a ~60 Hz tick for keys and announcements that only need Win32 + speech.
// Anything that reads game objects runs on the game's main thread instead (mod::GameFrame, via a hook).
static DWORD WINAPI ModThread(LPVOID) {
    std::wstring dir = ModuleDir(g_self) + L"dbh_access\\";
    log::Init(dir);
    {
        // The DLL's write time, as deploy.ps1 names the archived build (dumps/builds/<stamp>): __DATE__ only
        // changes when this file is recompiled.
        wchar_t path[MAX_PATH];
        WIN32_FILE_ATTRIBUTE_DATA fa{};
        SYSTEMTIME st{};
        FILETIME local{};
        if (GetModuleFileNameW(g_self, path, MAX_PATH) && GetFileAttributesExW(path, GetFileExInfoStandard, &fa))
            FileTimeToLocalFileTime(&fa.ftLastWriteTime, &local), FileTimeToSystemTime(&local, &st);
        LOG("Detroit Access starting (build %04u%02u%02u-%02u%02u%02u), pid %lu", st.wYear, st.wMonth, st.wDay,
            st.wHour, st.wMinute, st.wSecond, GetCurrentProcessId());
    }
    crash::Install();
    devflags::Load();
    text::LoadLanguage(text::GuessLanguageFromWindows());
    speech::Init();
    if (!buildgate::Check()) {
        speech::SayEvent(text::Mod("unsupported"));
        return 0;
    }
    hooks::Init();
    crash::KeepFilter();
    difilter::Retry();
    mod::Init();
    hooks::EnableAll();
    speech::SayEvent(text::Mod("loaded"));
    while (!g_quit) {
        input::Frame();
        mod::Tick();
        Sleep(16);
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = module;
        DisableThreadLibraryCalls(module);
        // Nothing under the loader lock: the real work starts on its own thread.
        HANDLE t = CreateThread(nullptr, 0, ModThread, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH && !reserved) {
        g_quit = true;
    }
    return TRUE;
}
