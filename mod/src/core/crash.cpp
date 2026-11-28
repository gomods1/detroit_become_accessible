// Unhandled-exception logging: faulting module+offset, a rough stack of return addresses, and a minidump.
#include <windows.h>

#include <dbghelp.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>

#include "core/crash.h"
#include "core/log.h"
#include "core/hooks.h"

namespace dbha::crash {
namespace {

LPTOP_LEVEL_EXCEPTION_FILTER g_prev = nullptr;
void (*g_gcHook)() = nullptr;  // OnGcCrash

void Describe(uintptr_t addr, char* out, size_t n) {
    HMODULE m = nullptr;
    char name[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(addr), &m) && m) {
        GetModuleFileNameA(m, name, MAX_PATH);
        const char* base = strrchr(name, '\\');
        snprintf(out, n, "%s+0x%llx", base ? base + 1 : name, (unsigned long long)(addr - uintptr_t(m)));
    } else {
        snprintf(out, n, "0x%llx (no module)", (unsigned long long)addr);
    }
}

static bool SafeRead(const uintptr_t* p, uintptr_t* out) {
    __try { *out = *p; return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Extra memory ranges for the next minidump (MemoryCallback): the GC lists walked at an AV in the collector.
struct Range {
    uintptr_t base;
    ULONG size;
};
Range g_extra[1024];
LONG g_extraCount = 0;
LONG g_extraNext = 0;

void AddRange(uintptr_t base, ULONG size) {
    if (base && g_extraCount < LONG(std::size(g_extra))) g_extra[g_extraCount++] = {base, size};
}

BOOL CALLBACK DumpCallback(PVOID, PMINIDUMP_CALLBACK_INPUT in, PMINIDUMP_CALLBACK_OUTPUT out) {
    if (in->CallbackType != MemoryCallback) return TRUE;
    if (g_extraNext >= g_extraCount) return FALSE;
    out->MemoryBase = g_extra[g_extraNext].base;
    out->MemorySize = g_extra[g_extraNext].size;
    ++g_extraNext;
    return TRUE;
}

// Scaleform AS3 collector (FUN_141053f00, decompiled): this = collector; three root lists {head +0x10/+0x20/+0x30,
// count +0x18/+0x28/+0x38} (null-terminated); the working list is circular around the sentinel node at +0x58 (its
// next +0x68, prev +0x70). GC node: +0 vtable, +8 refcount/colour flags, +0x10 next, +0x18 prev, +0x20 collector
// pointer | generation. At the crash (2026-11-27/28) the final destroy loop reached a node whose next was null:
// something linked a node of the working list into a null-terminated root list while the collector ran.
void LogGcLists(uintptr_t gc) {
    char where[MAX_PATH + 64];
    auto node = [&](const char* list, int i, uintptr_t n) {
        uintptr_t vt = 0, fl = 0, nx = 0, pv = 0;
        SafeRead(reinterpret_cast<uintptr_t*>(n), &vt);
        SafeRead(reinterpret_cast<uintptr_t*>(n + 8), &fl);
        SafeRead(reinterpret_cast<uintptr_t*>(n + 0x10), &nx);
        SafeRead(reinterpret_cast<uintptr_t*>(n + 0x18), &pv);
        Describe(vt, where, sizeof where);
        LOG("  gc %s[%d] %p vt %s flags %08x next %p prev %p", list, i, (void*)n, where, unsigned(fl), (void*)nx,
            (void*)pv);
        AddRange(n, 0x80);
        return std::pair{nx, pv};
    };
    AddRange(gc, 0x100);
    const uintptr_t sentinel = gc + 0x58;
    LOG("CRASH: AS3 GC %p lists (sentinel %p)", (void*)gc, (void*)sentinel);
    uintptr_t n = 0;
    SafeRead(reinterpret_cast<uintptr_t*>(sentinel + 0x10), &n);
    for (int i = 0; i < 400 && n && n != sentinel; ++i) n = node("work>", i, n).first;
    if (!n) LOG("  gc work> ends in null (corrupt)");
    SafeRead(reinterpret_cast<uintptr_t*>(sentinel + 0x18), &n);
    for (int i = 0; i < 400 && n && n != sentinel; ++i) n = node("work<", i, n).second;
    if (!n) LOG("  gc work< ends in null (corrupt)");
    for (int r = 0; r < 3; ++r) {
        uintptr_t head = 0, count = 0;
        SafeRead(reinterpret_cast<uintptr_t*>(gc + 0x10 + r * 0x10), &head);
        SafeRead(reinterpret_cast<uintptr_t*>(gc + 0x18 + r * 0x10), &count);
        LOG("  gc roots%d: %u nodes", r, unsigned(count));
        char list[8] = {'r', 'o', 'o', 't', char('0' + r), 0};
        for (int i = 0; i < 40 && head; ++i) head = node(list, i, head).first;
    }
}

void LogCrash(EXCEPTION_POINTERS* ep) {
    static volatile LONG once = 0;
    if (InterlockedExchange(&once, 1) == 0) {
        char where[MAX_PATH + 64];
        Describe(uintptr_t(ep->ExceptionRecord->ExceptionAddress), where, sizeof where);
        LOG("CRASH: code 0x%08lx at %s, thread %lu", ep->ExceptionRecord->ExceptionCode, where, GetCurrentThreadId());
        auto* sp = reinterpret_cast<uintptr_t*>(ep->ContextRecord->Rsp);
        for (int i = 0, shown = 0; i < 1024 && shown < 32; ++i) {
            uintptr_t v = 0;
            if (!SafeRead(sp + i, &v)) break;
            HMODULE m = nullptr;
            if (v > 0x10000 && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                                      GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                                  reinterpret_cast<LPCSTR>(v), &m)) {
                Describe(v, where, sizeof where);
                LOG("  stack[%d] %s", i, where);
                ++shown;
            }
        }
        std::wstring path = log::Dir() + L"DetroitAccess_crash.dmp";
        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION mei{GetCurrentThreadId(), ep, FALSE};
            MINIDUMP_CALLBACK_INFORMATION cb{DumpCallback, nullptr};
            g_extraNext = 0;
            BOOL ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f,
                                        MINIDUMP_TYPE(MiniDumpWithIndirectlyReferencedMemory | MiniDumpScanMemory),
                                        &mei, nullptr, &cb);
            CloseHandle(f);
            LOG("CRASH: minidump %s", ok ? "written" : "failed");
        }
    }
}

LONG WINAPI Filter(EXCEPTION_POINTERS* ep) {
    LogCrash(ep);
    return g_prev ? g_prev(ep) : EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

void LogBacktrace(const char* what) {
    void* frames[48];
    USHORT n = RtlCaptureStackBackTrace(1, 48, frames, nullptr);
    LOG("%s: thread %lu, %u frames", what, GetCurrentThreadId(), unsigned(n));
    char where[MAX_PATH + 64];
    for (USHORT i = 0; i < n; ++i) {
        Describe(uintptr_t(frames[i]), where, sizeof where);
        LOG("  bt[%u] %s", unsigned(i), where);
    }
}

namespace {

void WriteDump(const wchar_t* name) {
    std::wstring path = log::Dir() + name;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    BOOL ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f,
                                MINIDUMP_TYPE(MiniDumpWithIndirectlyReferencedMemory | MiniDumpScanMemory), nullptr,
                                nullptr, nullptr);
    CloseHandle(f);
    LOG("CRASH: minidump %s", ok ? "written" : "failed");
}

// abort() (uncaught C++ exception via std::terminate, pure-virtual call) ends in a fast-fail that skips the
// unhandled-exception filter; SIGABRT runs first.
void OnAbort(int) {
    static volatile LONG once = 0;
    if (InterlockedExchange(&once, 1) == 0) {
        LogBacktrace("CRASH: abort()");
        WriteDump(L"DetroitAccess_abort.dmp");
    }
}

void OnPurecall() {
    LogBacktrace("CRASH: pure virtual call");
    abort();
}

// First-chance C++ exceptions thrown by the mod's own code: log the type and where (a throw that escapes a thread
// is what reaches abort()).
LONG WINAPI CxxThrows(EXCEPTION_POINTERS* ep) {
    auto* r = ep->ExceptionRecord;
    // Fatal codes the game's own handlers may swallow before the top-level filter (silent load-time exits).
    DWORD code = r->ExceptionCode;
    if (code == 0xC0000374 || code == 0xC0000409 || code == 0xC00000FD || code == 0xC0000017 || code == 0xC000041D) {
        static volatile LONG once = 0;
        if (InterlockedExchange(&once, 1) == 0) {
            char where[MAX_PATH + 64];
            Describe(uintptr_t(r->ExceptionAddress), where, sizeof where);
            LOG("CRASH (first chance): code 0x%08lx at %s, thread %lu", code, where, GetCurrentThreadId());
            WriteDump(L"DetroitAccess_fatal.dmp");
        }
    }
    // Access violation inside Scaleform's AS3 garbage collector (FUN_141053f00, exe+0x1053f00..0x1054550): the
    // load-time crash of 2026-11-27 (exe+0x10543a0). The game's handlers end the process without reaching the
    // top-level filter, so log it here with the faulting context and write a dump.
    if (code == 0xC0000005) {
        uintptr_t base = uintptr_t(GetModuleHandleW(nullptr));
        uintptr_t at = uintptr_t(r->ExceptionAddress);
        if (at >= base + 0x1053f00 && at < base + 0x1054600) {
            static volatile LONG once = 0;
            if (InterlockedExchange(&once, 1) == 0) {
                LOG("CRASH (first chance): AV in the AS3 GC at exe+0x%llx, thread %lu, rdi %p rsi %p",
                    (unsigned long long)(at - base), GetCurrentThreadId(), (void*)ep->ContextRecord->Rdi,
                    (void*)ep->ContextRecord->Rsi);
                LogGcLists(uintptr_t(ep->ContextRecord->Rsi));
                if (g_gcHook) g_gcHook();  // the mod's recent AS3 activity (gfx)
                LogCrash(ep);  // stack scan + minidump with this context
            }
        }
    }
    if (r->ExceptionCode != 0xE06D7363 || r->NumberParameters < 4) return EXCEPTION_CONTINUE_SEARCH;
    uintptr_t image = r->ExceptionInformation[3];
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&CxxThrows), &self);
    if (image != uintptr_t(self)) return EXCEPTION_CONTINUE_SEARCH;
    static volatile LONG count = 0;
    if (InterlockedIncrement(&count) > 20) return EXCEPTION_CONTINUE_SEARCH;
    const char* type = "?";
    __try {
        auto* ti = reinterpret_cast<const int32_t*>(r->ExceptionInformation[2]);
        auto* cta = reinterpret_cast<const int32_t*>(image + ti[3]);       // CatchableTypeArray
        auto* ct = reinterpret_cast<const int32_t*>(image + cta[1]);       // first CatchableType
        type = reinterpret_cast<const char*>(image + ct[1] + 0x10);        // TypeDescriptor.name
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    char buf[300];
    snprintf(buf, sizeof buf, "C++ throw %s", type);
    LogBacktrace(buf);
    return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

void ReportStuckThread(DWORD tid, const char* why) {
    HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, tid);
    if (!th) {
        LOG("HANG: %s; cannot open thread %lu", why, tid);
        return;
    }
    static uintptr_t stack[4096];
    size_t n = 0;
    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    if (SuspendThread(th) != DWORD(-1)) {
        if (GetThreadContext(th, &ctx)) {
            auto* sp = reinterpret_cast<const uintptr_t*>(ctx.Rsp);
            for (; n < 4096; ++n)
                if (!SafeRead(sp + n, &stack[n])) break;
        }
        ResumeThread(th);
    }
    CloseHandle(th);
    char where[MAX_PATH + 64];
    Describe(uintptr_t(ctx.Rip), where, sizeof where);
    LOG("HANG: %s; thread %lu at %s", why, tid, where);
    int shown = 0;
    for (size_t i = 0; i < n && shown < 48; ++i) {
        HMODULE m = nullptr;
        if (stack[i] > 0x10000 &&
            GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCSTR>(stack[i]), &m)) {
            Describe(stack[i], where, sizeof where);
            LOG("  hang stack[%zu] %s", i, where);
            ++shown;
        }
    }
    WriteDump(L"DetroitAccess_hang.dmp");
}

// The game installs its own unhandled-exception filter later, which ends the process silently (no log, no dump:
// the load-time crashes of 2026-11-27). Keep ours in place and chain to theirs.
using SetFilterFn = LPTOP_LEVEL_EXCEPTION_FILTER(WINAPI*)(LPTOP_LEVEL_EXCEPTION_FILTER);
SetFilterFn g_realSet = nullptr;
LPTOP_LEVEL_EXCEPTION_FILTER WINAPI SetFilterDetour(LPTOP_LEVEL_EXCEPTION_FILTER f) {
    if (f == Filter) return g_realSet(f);
    LPTOP_LEVEL_EXCEPTION_FILTER old = g_prev;
    g_prev = f;
    LOG("crash: the game set an exception filter %p; chained behind the mod's", (void*)f);
    return old;
}

// Who ends the process: the load-time exits of 2026-11-27 left no exception behind.
using ExitProcessFn = void(WINAPI*)(UINT);
using TerminateProcessFn = BOOL(WINAPI*)(HANDLE, UINT);
using RtlExitFn = void(NTAPI*)(LONG);
ExitProcessFn g_exitProcess = nullptr;
TerminateProcessFn g_terminateProcess = nullptr;
RtlExitFn g_rtlExit = nullptr;
volatile LONG g_exitLogged = 0;
void WINAPI ExitProcessDetour(UINT code) {
    if (InterlockedExchange(&g_exitLogged, 1) == 0) {
        LOG("EXIT: ExitProcess(%u)", code);
        LogBacktrace("EXIT");
    }
    g_exitProcess(code);
}
BOOL WINAPI TerminateProcessDetour(HANDLE h, UINT code) {
    if ((h == GetCurrentProcess() || GetProcessId(h) == GetCurrentProcessId()) &&
        InterlockedExchange(&g_exitLogged, 1) == 0) {
        LOG("EXIT: TerminateProcess(self, %u)", code);
        LogBacktrace("EXIT");
    }
    return g_terminateProcess(h, code);
}
void NTAPI RtlExitDetour(LONG code) {
    if (InterlockedExchange(&g_exitLogged, 1) == 0) {
        LOG("EXIT: RtlExitUserProcess(%ld)", code);
        LogBacktrace("EXIT");
    }
    g_rtlExit(code);
}

void KeepFilter() {
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll"), nt = GetModuleHandleW(L"ntdll.dll");
    if (void* t = reinterpret_cast<void*>(GetProcAddress(k32, "ExitProcess")))
        hooks::CreateAt(t, reinterpret_cast<void*>(ExitProcessDetour), reinterpret_cast<void**>(&g_exitProcess), "ExitProcess");
    if (void* t = reinterpret_cast<void*>(GetProcAddress(k32, "TerminateProcess")))
        hooks::CreateAt(t, reinterpret_cast<void*>(TerminateProcessDetour), reinterpret_cast<void**>(&g_terminateProcess),
                        "TerminateProcess");
    if (void* t = reinterpret_cast<void*>(GetProcAddress(nt, "RtlExitUserProcess")))
        hooks::CreateAt(t, reinterpret_cast<void*>(RtlExitDetour), reinterpret_cast<void**>(&g_rtlExit),
                        "RtlExitUserProcess");
    void* target = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetUnhandledExceptionFilter"));
    if (target) hooks::CreateAt(target, reinterpret_cast<void*>(SetFilterDetour), reinterpret_cast<void**>(&g_realSet),
                                "SetUnhandledExceptionFilter");
}

void OnGcCrash(void (*fn)()) { g_gcHook = fn; }

void Install() {
    g_prev = SetUnhandledExceptionFilter(Filter);
    signal(SIGABRT, OnAbort);
    _set_purecall_handler(OnPurecall);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    AddVectoredExceptionHandler(1, CxxThrows);
}

}  // namespace dbha::crash
