"""Lua 5.1 bytecode lister for DBH chunks (extract/lua/*.luac).
Header (verified on extract/lua/00157_0.luac): '\\x1bLuaQ' 00 01 04 04 04 04 00 -> little endian, int / size_t /
Instruction / lua_Number all 4 bytes, lua_Number is a float.
Usage: python -I tools/luadis.py file.luac [-s] (-s: strings/constants only per function)."""
import struct, sys

OPS = ('MOVE LOADK LOADBOOL LOADNIL GETUPVAL GETGLOBAL GETTABLE SETGLOBAL SETUPVAL SETTABLE NEWTABLE SELF ADD SUB '
       'MUL DIV MOD POW UNM NOT LEN CONCAT JMP EQ LT LE TEST TESTSET CALL TAILCALL RETURN FORLOOP FORPREP TFORLOOP '
       'SETLIST CLOSE CLOSURE VARARG').split()
ABX = {'LOADK', 'GETGLOBAL', 'SETGLOBAL', 'CLOSURE'}
ASBX = {'JMP', 'FORLOOP', 'FORPREP'}


class R:
    def __init__(s, d): s.d, s.p = d, 0
    def u8(s): v = s.d[s.p]; s.p += 1; return v
    def i32(s): v = struct.unpack_from('<i', s.d, s.p)[0]; s.p += 4; return v
    def u32(s): v = struct.unpack_from('<I', s.d, s.p)[0]; s.p += 4; return v
    def f32(s): v = struct.unpack_from('<f', s.d, s.p)[0]; s.p += 4; return v
    def str(s):
        n = s.u32()
        if n == 0: return None
        v = s.d[s.p:s.p + n - 1]; s.p += n; return v.decode('latin1')


def func(r):
    f = {'src': r.str(), 'line': r.i32(), 'last': r.i32(), 'nup': r.u8(), 'npar': r.u8(), 'va': r.u8(), 'stk': r.u8()}
    f['code'] = [r.u32() for _ in range(r.i32())]
    k = []
    for _ in range(r.i32()):
        t = r.u8()
        if t == 0: k.append(None)
        elif t == 1: k.append(bool(r.u8()))
        elif t == 3: k.append(r.f32())
        elif t == 4: k.append(r.str())
        else: raise ValueError(f'const type {t} at {r.p}')
    f['k'] = k
    f['p'] = [func(r) for _ in range(r.i32())]
    n = r.i32(); r.p += 4 * n                            # lineinfo (count first: r.p += f(r) loses f's advance)
    f['loc'] = []
    for _ in range(r.i32()): f['loc'].append(r.str()); r.i32(); r.i32()
    f['up'] = [r.str() for _ in range(r.i32())]
    return f


def rk(f, x):
    return repr(f['k'][x - 256]) if x >= 256 else f'r{x}'


def dump(f, path='main', only_k=False):
    print(f'--- function {path} (params {f["npar"]}, upvals {f["up"]}, locals {[l for l in f["loc"]]})')
    if only_k:
        print('   K:', [x for x in f['k']])
    else:
        for pc, ins in enumerate(f['code']):
            op = OPS[ins & 63]; a = (ins >> 6) & 255; c = (ins >> 14) & 511; b = (ins >> 23) & 511
            bx = ins >> 14; sbx = bx - 131071
            if op in ABX:
                extra = f' ; {f["k"][bx]!r}' if op != 'CLOSURE' else f' ; fn {bx}'
                s = f'{op} r{a} {bx}{extra}'
            elif op in ASBX: s = f'{op} r{a} -> {pc + 1 + sbx}'
            elif op in ('GETTABLE', 'SELF'): s = f'{op} r{a} r{b} [{rk(f, c)}]'
            elif op == 'SETTABLE': s = f'{op} r{a}[{rk(f, b)}] = {rk(f, c)}'
            elif op in ('EQ', 'LT', 'LE', 'ADD', 'SUB', 'MUL', 'DIV', 'MOD', 'POW'):
                s = f'{op} {a} {rk(f, b)} {rk(f, c)}'
            elif op in ('GETUPVAL', 'SETUPVAL'): s = f'{op} r{a} u{b}' + (f' ; {f["up"][b]}' if b < len(f['up']) else '')
            else: s = f'{op} {a} {b} {c}'
            print(f'  {pc:4} {s}')
    for i, p in enumerate(f['p']): dump(p, f'{path}.{i}', only_k)


def main():
    d = open(sys.argv[1], 'rb').read()
    assert d[:4] == b'\x1bLua' and d[4] == 0x51, 'not Lua 5.1'
    r = R(d); r.p = 12
    dump(func(r), only_k='-s' in sys.argv)


if __name__ == '__main__':
    main()
