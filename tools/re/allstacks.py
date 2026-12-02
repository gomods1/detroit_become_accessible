"""Every thread of a minidump: its id, RIP, and the code addresses found on its stack (module+offset, rough: any
qword pointing into a module's image). For hangs (DetroitAccess_hang.dmp): who waits on what.
Usage: python tools/re/allstacks.py file.dmp [max_per_thread=24] [module filter, e.g. dinput8]"""
import sys, struct
from minidump.minidumpfile import MinidumpFile

mf = MinidumpFile.parse(sys.argv[1])
rd = mf.get_reader()
maxn = int(sys.argv[2]) if len(sys.argv) > 2 else 24
filt = sys.argv[3].lower() if len(sys.argv) > 3 else None
mods = [(m.baseaddress, m.baseaddress + m.size, m.name.replace(chr(92), '/').split('/')[-1]) for m in mf.modules.modules]


def where(a):
    for b, e, n in mods:
        if b <= a < e:
            return f'{n}+{a - b:#x}'
    return None


ctx = {}
for t in mf.threads.threads:
    rsp = rip = None
    try:
        c = t.ContextObject
        rsp, rip = c.Rsp, c.Rip
    except Exception:
        pass
    out = []
    if rsp:
        data = b''
        for size in (0x3000, 0x2000, 0x1000, 0x800, 0x400):  # the dump holds rsp..stack base only
            try:
                data = rd.read(rsp, size)
                break
            except Exception:
                continue
        for i in range(0, len(data) - 7, 8):
            v = struct.unpack_from('<Q', data, i)[0]
            w = where(v)
            if w and not w.startswith(('ntdll', 'KERNELBASE', 'KERNEL32')) or (w and len(out) < 3):
                out.append(w)
            if len(out) >= maxn:
                break
    names = ' '.join(out)
    if filt and filt not in names.lower():
        continue
    print(f'thread {t.ThreadId}: rip {where(rip) if rip else "?"}')
    print('   ' + names)
