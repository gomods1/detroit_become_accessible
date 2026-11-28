"""Dump Lua 5.1 chunks from BigFile class 0x3f (SBCHK___) to extract/lua/<oid>_<n>.luac.
Header seen: '\x1bLuaQ' 00 01 04 04 04 04 00 -> int/size_t/Instruction/lua_Number all 4 bytes, float numbers."""
import sys, os, re
sys.path.insert(0, os.path.dirname(__file__))
from bigfile import BigFile, payload
b = BigFile(); out = sys.argv[1] if len(sys.argv) > 1 else 'extract/lua'
os.makedirs(out, exist_ok=True); n = 0
for e in b.by_class(0x3f):
    u = payload(b.read(e))
    offs = [m.start() for m in re.finditer(rb'\x1bLuaQ\x00', u)]
    for i, o in enumerate(offs):
        end = offs[i+1] if i+1 < len(offs) else len(u)
        open(f'{out}/{e.oid:05x}_{i}.luac', 'wb').write(u[o:end]); n += 1
print('chunks', n)
