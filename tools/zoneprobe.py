"""Read-only probe of SCRIPT_ZONE geometry (re/NAV_RE.md section 'Zones'): zone entity +0x958 = list of shapes
(node: +0 rec, +0x10 next; rec+0x30 = shape object; shape+0x148 handle -> +0x30 scene node, world matrix at +0x80).
Usage: python tools/zoneprobe.py [name filter]   (run without -I: imports memscan)"""
import sys, os, struct, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from entprobe import p, sq, d, records, rec_name

def shapes(ent):
    out = []
    n = sq(ent + 0x958); guard = 0
    while n and guard < 64:
        rec = sq(n); shape = sq(rec + 0x30) if rec else 0
        if shape:
            t = sq(shape + 0x148); node = sq(t + 0x30) if t and (d(t) >> 29) & 1 else 0
            if node:
                m = struct.unpack('<16f', p.read(node + 0x80, 64))
                sx = math.sqrt(m[0]**2 + m[1]**2 + m[2]**2); sz = math.sqrt(m[8]**2 + m[9]**2 + m[10]**2)
                sy = math.sqrt(m[4]**2 + m[5]**2 + m[6]**2)
                out.append((shape, tuple(round(v, 2) for v in m[12:15]), (round(sx, 2), round(sy, 2), round(sz, 2)),
                            hex(sq(shape))))
            else:
                out.append((shape, None, None, hex(sq(shape))))
        n = sq(n + 0x10); guard += 1
    return out

flt = sys.argv[1].lower() if len(sys.argv) > 1 else ''
for r in records(0xfc5):
    name = rec_name(r)
    if flt not in name.lower() or not (d(r) >> 21) & 1: continue
    ent = sq(r + 0x30)
    print(name, hex(ent))
    for s in shapes(ent):
        print('   shape', hex(s[0]), 'vtbl', s[3], 'pos', s[1], 'scale', s[2])
