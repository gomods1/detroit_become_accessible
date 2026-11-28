"""Faulting thread of a minidump: exception, code addresses on its stack (module+offset), and C++ type names
(.?AV...) referenced from the stack. Usage: dumpstack.py file.dmp"""
import sys, struct, re
from minidump.minidumpfile import MinidumpFile
mf = MinidumpFile.parse(sys.argv[1])
rd = mf.get_reader()
mods = [(m.baseaddress, m.baseaddress + m.size, m.name.replace(chr(92), '/').split('/')[-1]) for m in mf.modules.modules]
def where(a):
    for b, e, n in mods:
        if b <= a < e: return f'{n}+{a-b:#x}'
    return None
exc = mf.exception.exception_records[0] if mf.exception else None
tid = exc.ThreadId if exc else None
if exc:
    r = exc.ExceptionRecord
    print('exception', getattr(r.ExceptionCode,'name',r.ExceptionCode), 'at', where(r.ExceptionAddress) or hex(r.ExceptionAddress), 'thread', tid)
    print('params', [hex(x) if isinstance(x,int) else x for x in r.ExceptionInformation[:r.NumberParameters]])
for t in mf.threads.threads:
    if tid is not None and t.ThreadId != tid: continue
    sp = t.Stack.StartOfMemoryRange; size = t.Stack.MemoryLocation.DataSize
    data = rd.read(sp, size)
    print('thread', t.ThreadId, 'stack', hex(sp), size)
    shown = 0
    for i in range(0, len(data) - 8, 8):
        v = struct.unpack_from('<Q', data, i)[0]
        w = where(v)
        if w and ('dinput8' in w.lower() or shown < 60):
            print(f'  [{i//8}] {w}'); shown += 1
    # type names referenced: scan dinput8 data around pointers
    seen = set()
    for i in range(0, len(data) - 8, 8):
        v = struct.unpack_from('<Q', data, i)[0]
        w = where(v)
        if w and 'dinput8' in w.lower():
            try:
                s = rd.read(v, 64)
                m = re.match(rb'\.\?A[VU][\w@?$]+', s)
                if m and m.group() not in seen: seen.add(m.group()); print('  type', m.group().decode())
            except Exception: pass
