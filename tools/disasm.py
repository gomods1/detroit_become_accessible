"""Disassemble the game exe at a VA (image base 0x140000000). Usage: disasm.py <va> [count]"""
import sys, struct, capstone
EXE = r"S:\steam\steamapps\common\Detroit Become Human\DetroitBecomeHuman.exe"
d = open(EXE, 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]; nsec = struct.unpack_from('<H', d, pe+6)[0]; optsz = struct.unpack_from('<H', d, pe+20)[0]
secs = [struct.unpack_from('<IIII', d, pe+24+optsz+40*i+8) for i in range(nsec)]
def off(va):
    r = va - 0x140000000
    for vsz, v, rsz, raw in secs:
        if v <= r < v + max(vsz, rsz): return r - v + raw
va = int(sys.argv[1], 16); n = int(sys.argv[2]) if len(sys.argv) > 2 else 60
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
o = off(va)
for i, ins in enumerate(md.disasm(d[o:o+n*15], va)):
    if i >= n: break
    print(f'{ins.address:x}  {ins.bytes.hex():<24} {ins.mnemonic} {ins.op_str}')
