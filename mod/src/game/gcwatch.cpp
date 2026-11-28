// Scaleform AS3 GC node release (FUN_140e695f0, decompiled 2026-11-28): called after a node's reference count was
// decremented. Node: +8 flags (refcount = low 22 bits, colour = bits 28-30, 0x01000000 "in a collector list",
// 0x80000000 "buffered root"), +0x10 next, +0x18 prev, +0x20 collector | generation. With a non-zero count and the
// node in no list, it pushes the node onto a root list of its collector (next = old head, prev = 0) unless the
// collector is scanning (collector +0x94 bit 8).
//
// The load crash (AV in the collector, exe+0x10543a0): during a movie's final collection a node of the kill list
// was pushed onto root list 0 by such a release, its next became null, the kill loop freed it and then read null.
// This hook stops exactly that push: a node still linked in the working list while its collector is collecting
// (+0x94 bit 4) is left where it is (logged with the releaser's stack). Every other release runs unchanged.
//
// Session 10 (2026-11-28): two more crashes with the guard in place and no BLOCKED line. In the collector's final
// loop the nodes before the current one are already freed, so "prev->next == node" reads freed memory and says "not
// linked" (crash 2: a pinned node, flags 007fffff, pushed as "normal" 0.1 ms before the AV). So now every push during
// a collection is skipped unless the collector itself asks for it (its one call, exe+0x1054319, re-buffers nodes it
// already unlinked). Skipping is what the engine itself does while it scans (+0x94 bit 8): the node keeps its count
// and only misses the root buffer, i.e. at worst a cycle is collected later or leaks with its movie's heap.
#include "game/gcwatch.h"

#include <windows.h>

#include <atomic>
#include <intrin.h>
#include <cstdint>

#include "core/crash.h"
#include "core/hooks.h"
#include "core/log.h"

namespace dbha::gcwatch {
namespace {

constexpr uintptr_t kRvaGcRelease = 0xe695f0;
constexpr uintptr_t kRvaCollectorCallRet = 0x105431e;  // return address of the collector's own call (0x1054319)
using ReleaseFn = void(__fastcall*)(uintptr_t node);
ReleaseFn o_Release = nullptr;

bool Read32(uintptr_t a, uint32_t* out) {
    __try { *out = *reinterpret_cast<const uint32_t*>(a); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool Read64(uintptr_t a, uintptr_t* out) {
    __try { *out = *reinterpret_cast<const uintptr_t*>(a); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// True when the push must not happen: the node is still linked in its collector's working list (its prev node
// points back at it; nodes of the null-terminated root lists carry 0x80000000 and never get here). Pushing it would
// cut that list (next = old root head, often null) while the collector walks it. Leaving it lets the collector
// finish it as it intended (the crash: the kill loop freed such a node and then followed its null next).
bool MustBlock(uintptr_t node, uintptr_t ret) {
    uint32_t flags = 0, gcFlags = 0;
    uintptr_t gc = 0, vt = 0, prev = 0, prevNext = 0, next = 0;
    if (!Read32(node + 8, &flags) || !Read64(node + 0x20, &gc)) return false;
    gc &= ~uintptr_t(3);
    if (!gc || !Read32(gc + 0x94, &gcFlags)) return false;
    const bool pushes = (flags & 0x3fffff) != 0 && (flags & 0x70000000) != 0x30000000 && (flags & 0x81000000) == 0 &&
                        (gcFlags & 8) == 0;
    if (!pushes || !(gcFlags & 4)) return false;  // no push, or no collection running: nothing to guard
    if (ret == hooks::Base() + kRvaCollectorCallRet) return false;  // the collector re-buffers an unlinked node
    Read64(node + 0x10, &next);
    const bool linked = Read64(node + 0x18, &prev) && prev && Read64(prev + 0x10, &prevNext) && prevNext == node;
    static std::atomic<int> blocked{0}, skipped{0};
    if ((linked ? blocked++ : skipped++) < (linked ? 20 : 8)) {
        Read64(node, &vt);
        LOG("gcwatch: %s root push during a collection: node %p vt exe+0x%llx flags %08x next %p prev %p, "
            "collector %p flags %02x, caller exe+0x%llx",
            linked ? "BLOCKED" : "skipped", (void*)node, (unsigned long long)(vt - hooks::Base()), flags,
            (void*)next, (void*)prev, (void*)gc, gcFlags & 0xff, (unsigned long long)(ret - hooks::Base()));
        if (linked) crash::LogBacktrace("gcwatch: releaser");
    }
    return true;
}

void __fastcall My_Release(uintptr_t node) {
    if (MustBlock(node, reinterpret_cast<uintptr_t>(_ReturnAddress()))) return;
    o_Release(node);
}

}  // namespace

void Install() { hooks::Install(kRvaGcRelease, &My_Release, &o_Release, "Scaleform AS3 GC node release (watch)"); }

}  // namespace dbha::gcwatch
