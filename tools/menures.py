"""Extract Scaleform movies + assets from MENU_RES objects (BigFile class 0x4652) to extract/gfx/<res>/<file>.
MENU_RES (LE): u32 ver(6) u32 size u32 nlen name u32 flen fontlib f32 f32 u8 u32 nfiles, nfiles*(u32 nlen name u32 size data).
Verified 2026-11-24 on obj 0x50 (MP_TEXTBLOCK_01.gfx starts 'GFX\x15')."""
import sys, os, struct
sys.path.insert(0, os.path.dirname(__file__))
from bigfile import BigFile, payload
def rd_str(u, p):
    n, = struct.unpack_from('<I', u, p); return u[p+4:p+4+n].decode('latin-1'), p+4+n
b = BigFile(); out = sys.argv[1] if len(sys.argv) > 1 else 'extract/gfx'
names = []
for e in b.by_class(0x4652):
    u = payload(b.read(e)); p = u.find(b'MENU_RES')
    if p < 0: print('no MENU_RES', e); continue
    p += 8; ver, size = struct.unpack_from('<II', u, p); p += 8
    name, p = rd_str(u, p); font, p = rd_str(u, p)
    p += 9
    n, = struct.unpack_from('<I', u, p); p += 4
    if n > 10000: print('bad count', e, name, n); continue
    d = os.path.join(out, os.path.splitext(name)[0]); os.makedirs(d, exist_ok=True)
    for _ in range(n):
        fn, p = rd_str(u, p); sz, = struct.unpack_from('<I', u, p); p += 4
        open(os.path.join(d, os.path.basename(fn)), 'wb').write(u[p:p+sz]); p += sz
    names.append((e.oid, name, n))
for oid, name, n in sorted(names, key=lambda x: x[1]): print(f'{oid:#06x} {name} {n}')
