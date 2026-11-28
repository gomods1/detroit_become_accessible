"""Read-only probe of the running game's script entities (see re/NAV_RE.md).
Usage: python tools/entprobe.py [classid_hex ...]   (default: CHARACTER 0xfa6, SCRIPT_OBJECT 0xfa5, SCRIPT_LOCATOR 0x11da)
Prints name, objId, position (x, y=up, z) and yaw (deg, atan2 of the node's third row) of every instance, plus the
GS_GAME_CONFIG player-entity handle. Run without -I (imports tools/memscan.py)."""
import sys, os, struct, math, ctypes, ctypes.wintypes as W
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from memscan import Proc

p = Proc()
_mods = (ctypes.c_void_p * 1024)(); _need = W.DWORD()
ctypes.WinDLL('psapi').EnumProcessModules(p.h, _mods, ctypes.sizeof(_mods), ctypes.byref(_need))
BASE = _mods[0]

def sq(a):
    b = p.read(a, 8); return struct.unpack('<Q', b)[0] if len(b) == 8 else 0
def d(a):
    b = p.read(a, 4); return struct.unpack('<I', b)[0] if len(b) == 4 else 0
def g(va): return BASE + (va - 0x140000000)
def cstr(a, n=80): return p.read(a, n).split(b'\0')[0].decode('latin1') if a else ''

def class_desc(cid):                        # FUN_1405665b0
    t = sq(g(0x142a149c0)); b = t + (cid // 1000) * 0x10
    return sq(sq(b + 8) + (cid % 1000) * 8) if cid % 1000 < d(b) else 0

def records(cid):                           # class desc +0x200 bucket array, +0x208 count; chain via rec+0x10
    ds = class_desc(cid)
    if not ds: return
    arr, n = sq(ds + 0x200), d(ds + 0x208)
    seen = set()                            # the array holds chain ends: walk both +0x10 and +0x18 (2026-11-25)
    for j in range(n if n <= 4096 else 0):
        start = sq(arr + j * 8)
        for link in (0x10, 0x18):
            r = sq(start + link) if link == 0x18 and start else start
            while r and r not in seen:
                seen.add(r); yield r; r = sq(r + link)

def rec_name(r): return cstr(sq(sq(r + 0x20)))

def node_of(ent):                           # FUN_1408b11e0
    h = sq(ent + 0x5c8)
    if not h or not (d(h) >> 21) & 1: return 0
    o = sq(h + 0x30); t = sq(o + 0x148) if o else 0
    return sq(t + 0x30) if t else 0

def pose(ent):
    n = node_of(ent)
    if not n: return None, None
    m = struct.unpack('<16f', p.read(n + 0x80, 64))   # world matrix rows X,Y,Z,T
    return tuple(round(x, 3) for x in m[12:15]), round(math.degrees(math.atan2(m[8], m[10])), 1)

def player_handle():                        # GS_GAME_CONFIG (DAT_142a177b0) +0x160 -> inst; idx inst+0x760
    gc = sq(g(0x142a177b0)); inst = sq(gc + 0x160) if gc else 0
    if not inst: return None
    i = d(inst + 0x760)
    return sq(inst + 0x248 + i * 0x150) if i < 4 else None

if __name__ == '__main__':
    cids = [int(a, 16) for a in sys.argv[1:]] or [0xfa6, 0xfa5, 0x11da]
    h = player_handle()
    print('player handle', hex(h) if h else h, '-> entity', hex(sq(h + 0x30)) if h else '-')
    for cid in cids:
        ds = class_desc(cid)
        print('==', hex(cid), cstr(sq(ds + 0x10)) if ds else '?')
        for r in records(cid):
            ent = sq(r + 0x30)
            pos, yaw = pose(ent) if ent and (d(r) >> 21) & 1 else (None, None)
            print(f'  {rec_name(r):40s} oid={d(r + 8):#x} ent={ent:#x} pos={pos} yaw={yaw}')
