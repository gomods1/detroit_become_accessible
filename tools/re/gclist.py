"""Walk a Scaleform AS3 GC object list in a minidump (crash triage of exe+0x10543a0).
Each node: +0 vtable, +8 flags/refcount, +0x10 next, +0x18 prev, +0x20 generation bits.
Usage: python tools/re/gclist.py file.dmp <first node hex> <sentinel hex>"""
import logging
import struct
import sys

logging.disable(logging.CRITICAL)
from minidump.minidumpfile import MinidumpFile  # noqa: E402

mf = MinidumpFile.parse(sys.argv[1])
r = mf.get_reader()
mods = [(m.baseaddress, m.baseaddress + m.size, m.name.replace(chr(92), '/').split('/')[-1])
        for m in mf.modules.modules]


def where(a):
    for b, e, n in mods:
        if b <= a < e:
            return f"{n}+0x{a - b:x}"
    return hex(a)


def q(a):
    return struct.unpack('<Q', r.read(a, 8))[0]


def d(a):
    return struct.unpack('<I', r.read(a, 4))[0]


a = int(sys.argv[2], 16)
sent = int(sys.argv[3], 16)
for i in range(400):
    try:
        n = q(a + 0x10)
        print(i, hex(a), 'vt', where(q(a)), 'flags %08x' % d(a + 8), 'next', hex(n), 'prev', hex(q(a + 0x18)),
              '+20 %x' % q(a + 0x20))
    except Exception:
        print(i, hex(a), 'unreadable')
        break
    if n in (sent, 0):
        print('end', hex(n))
        break
    a = n
