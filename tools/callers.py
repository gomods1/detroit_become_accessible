"""Direct callers of a function in the game exe: every E8 rel32 call in executable sections that targets it, with the
function containing the call (from re/functions.tsv when available). Usage: python -I tools/callers.py <va> [<va> ...]"""
import os, struct, sys
EXE = r"S:\steam\steamapps\common\Detroit Become Human\DetroitBecomeHuman.exe"
BASE = 0x140000000
d = open(EXE, 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec = struct.unpack_from('<H', d, pe + 6)[0]
optsz = struct.unpack_from('<H', d, pe + 20)[0]
secs = []
for i in range(nsec):
    h = pe + 24 + optsz + 40 * i
    name = d[h:h + 8].rstrip(b'\0').decode('latin-1')
    vsz, va, rsz, raw = struct.unpack_from('<IIII', d, h + 8)
    chars = struct.unpack_from('<I', d, h + 36)[0]
    secs.append((name, vsz, va, rsz, raw, chars))
funcs = []
ft = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 're', 'functions.tsv')
if os.path.exists(ft):
    for line in open(ft, encoding='utf-8', errors='replace'):
        p = line.split('\t')
        try:
            funcs.append((int(p[0], 16), p[1].strip()))
        except (ValueError, IndexError):
            pass
    funcs.sort()
import bisect
def owner(va):
    i = bisect.bisect_right(funcs, (va, '\uffff')) - 1
    return funcs[i] if i >= 0 else (0, '?')
targets = [int(a, 16) for a in sys.argv[1:]]
for name, vsz, va, rsz, raw, chars in secs:
    if not chars & 0x20000000:  # IMAGE_SCN_MEM_EXECUTE
        continue
    blob = d[raw:raw + rsz]
    i = blob.find(b'\xe8')
    while i != -1:
        if i + 5 <= len(blob):
            src = BASE + va + i
            dst = (src + 5 + struct.unpack_from('<i', blob, i + 1)[0]) & 0xffffffffffffffff
            if dst in targets:
                f = owner(src)
                print(f'{dst:x} <- {src:x} in {f[0]:x} {f[1]}')
        i = blob.find(b'\xe8', i + 1)
