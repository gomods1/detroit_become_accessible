import struct, capstone, sys
f=open(r'S:\steam\steamapps\common\Detroit Become Human\DetroitBecomeHuman.exe','rb').read()
pe=struct.unpack_from('<I',f,0x3c)[0]; n=struct.unpack_from('<H',f,pe+6)[0]; opt=struct.unpack_from('<H',f,pe+20)[0]
sec=pe+24+opt
for i in range(n):
    if f[sec+i*40:sec+i*40+5]==b'.text':
        va=struct.unpack_from('<I',f,sec+i*40+12)[0]; ra=struct.unpack_from('<I',f,sec+i*40+20)[0]; rs=struct.unpack_from('<I',f,sec+i*40+16)[0]
def off(a): return a-0x140000000-va+ra
md=capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
mode=sys.argv[1]
if mode=='range':
    a=int(sys.argv[2],16); b=int(sys.argv[3],16)
    for ins in md.disasm(f[off(a):off(b)], a): print(hex(ins.address), ins.mnemonic, ins.op_str)
elif mode=='callers':
    t=int(sys.argv[2],16); text=f[ra:ra+rs]; base=0x140000000+va
    i=text.find(b'\xe8')
    import re
    for m in re.finditer(b'[\xe8\xe9]', text):
        o=m.start()
        if o+5>len(text): break
        rel=struct.unpack_from('<i',text,o+1)[0]
        if base+o+5+rel==t: print(hex(base+o), 'call' if text[o]==0xe8 else 'jmp')
