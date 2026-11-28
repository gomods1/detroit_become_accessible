"""Find a byte pattern in the game exe's executable sections ('??' = any byte) and print each hit with its function
(re/functions.tsv). Usage: python -I tools/bytescan.py "c6 ?? ea 02 00 00 01" """
import bisect, os, re, struct, sys
EXE = r"S:\steam\steamapps\common\Detroit Become Human\DetroitBecomeHuman.exe"
BASE = 0x140000000
d = open(EXE, 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec = struct.unpack_from('<H', d, pe + 6)[0]
optsz = struct.unpack_from('<H', d, pe + 20)[0]
funcs = []
ft = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 're', 'functions.tsv')
for line in open(ft, encoding='utf-8', errors='replace'):
    p = line.split('\t')
    try: funcs.append((int(p[0], 16), p[1].strip()))
    except (ValueError, IndexError): pass
funcs.sort()
def owner(va):
    i = bisect.bisect_right(funcs, (va, '\uffff')) - 1
    return funcs[i] if i >= 0 else (0, '?')
pat = re.compile(b''.join(b'.' if t == '??' else re.escape(bytes([int(t, 16)])) for t in sys.argv[1].split()), re.S)
for i in range(nsec):
    h = pe + 24 + optsz + 40 * i
    vsz, va, rsz, raw = struct.unpack_from('<IIII', d, h + 8)
    if not struct.unpack_from('<I', d, h + 36)[0] & 0x20000000: continue
    for m in pat.finditer(d[raw:raw + rsz]):
        src = BASE + va + m.start()
        f = owner(src)
        print(f'{src:x} in {f[0]:x} {f[1]}  {m.group().hex()}')
