"""Read-only probe: list the ACTION3D interactions of the running game (see re/NAV_RE.md section 6).
Usage: python tools/actprobe.py [--all]   (default hides the 'local CATTLocator' movement actions)
Per action: context, group tag, locator name, anchor position (locator node; A+0x590 when computed this frame),
state flags (V = visible, I = interactive, H = hidden by user), horizontal distance to the player, and - only while an
activation config is attached - the label key, activation radius / angles / screen zone and input type.
Run without -I (imports tools/memscan.py via entprobe)."""
import sys, os, struct, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import entprobe as E

p, sq, d, cs = E.p, E.sq, E.d, E.cstr

def f(a):
    b = p.read(a, 4)
    return struct.unpack('<f', b)[0] if len(b) == 4 else float('nan')

def vec(a): return tuple(round(f(a + 4 * i), 3) for i in range(3))

def lst(a):                                     # engine array {T* data; u32 count<<1 | flag; u32 cap}
    return sq(a), d(a + 8) >> 1

def actions():
    m = sq(E.g(0x142b43fc0))                    # ACTION3D_MANAGER
    if not m: return
    arr, n = lst(m + 0x18)                      # contexts
    for i in range(min(n, 64)):
        c = sq(arr + 8 * i); gr = sq(c + 0xb0); k = 0
        while gr and k < 64:                    # groups (next +0x10), tag string object at +0x18
            k += 1; a = sq(gr + 0x78); j = 0
            while a and j < 512:                # actions (next +0x10)
                j += 1; yield c, gr, a; a = sq(a + 0x10)
            gr = sq(gr + 0x10)

def player_pos():
    h = E.player_handle()
    ent = sq(h + 0x30) if h else 0
    return E.pose(ent)[0] if ent else None

def describe(c, gr, a, pp):
    rec = sq(a + 0x190)
    name = E.rec_name(rec) if rec else ''
    ent = sq(rec + 0x30) if rec and (d(rec) >> 21) & 1 else 0
    pos = E.pose(ent)[0] if ent else None
    fl = d(a + 0x570)
    st = ('V' if fl & 2 else '-') + ('I' if fl & 1 else '-') + ('H' if fl & 0x80 else '-')
    if p.read(a + 0x574, 1) == b'\x01': pos = vec(a + 0x590)        # anchor used by the tests this frame
    dist = math.hypot(pos[0] - pp[0], pos[2] - pp[2]) if pos and pp else float('nan')
    vm = d(a + 0x1a8)
    vis = f'vis[mode={vm} r1={f(a + 0x2e8):.1f} r2={f(a + 0x310):.1f}]'
    s = f'{st} {name or "?":30s} pos={pos} d={dist:5.1f} tag={cs(sq(gr + 0x18))!r} {vis}'
    cfg = sq(a + 0x560)
    if cfg:
        inp = sq(cfg + 0x110)
        s += (f'\n      label={cs(sq(cfg + 0xa0))!r} radius={f(cfg + 0x20):.2f}'
              f' angles=({math.degrees(f(cfg + 0x24)):.0f},{math.degrees(f(cfg + 0x28)):.0f})'
              f' cosMin={f(cfg + 0x104):.3f} noAngleR={f(cfg + 0x2c):.2f}'
              f' zone={p.read(cfg + 0x80, 1).hex()}:c({f(cfg + 0x84):.2f},{f(cfg + 0x88):.2f})'
              f'h({f(cfg + 0x8c):.2f},{f(cfg + 0x90):.2f}) input={d(inp + 8) if inp else -1}'
              f' camDist={f(a + 0x578):.2f} screen=({f(a + 0x580):.2f},{f(a + 0x584):.2f})')
    return name, s

if __name__ == '__main__':
    show_all = '--all' in sys.argv
    pp = player_pos(); print('player', pp)
    last = None
    for c, gr, a in actions():
        try:
            name, s = describe(c, gr, a, pp)
        except Exception as e:                  # objects can be freed while we read
            name, s = '?', f'read error {e}'
        if not show_all and name.startswith('local CATT'): continue
        if c != last: print(f'context {c:#x}'); last = c
        print(f'  {a:#x} {s}')
