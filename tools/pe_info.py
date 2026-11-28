import struct, sys, hashlib
p = sys.argv[1]
d = open(p,'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
mach, nsec, ts = struct.unpack_from('<HHI', d, pe+4)
optsz = struct.unpack_from('<H', d, pe+20)[0]
opt = pe+24
magic = struct.unpack_from('<H', d, opt)[0]
print('machine', hex(mach), 'timestamp', ts, 'magic', hex(magic))
print('sha256', hashlib.sha256(d).hexdigest())
imgbase = struct.unpack_from('<Q', d, opt+24)[0]
ndd = struct.unpack_from('<I', d, opt+108)[0]
dd = [struct.unpack_from('<II', d, opt+112+8*i) for i in range(ndd)]
secs=[]
so = opt+optsz
import math
for i in range(nsec):
    name = d[so+40*i:so+40*i+8].rstrip(b'\0').decode(errors='replace')
    vsz, va, rsz, raw = struct.unpack_from('<IIII', d, so+40*i+8)
    chunk = d[raw:raw+rsz]
    ent = 0
    if chunk:
        cnt=[0]*256
        for b in chunk[:4000000]: cnt[b]+=1
        n=min(len(chunk),4000000)
        ent=-sum(c/n*math.log2(c/n) for c in cnt if c)
    secs.append((name,va,vsz,raw,rsz))
    print(f'{name:8} va={va:#x} vsz={vsz:#x} raw={raw:#x} rsz={rsz:#x} ent={ent:.2f}')
def rva2off(r):
    for n,va,vsz,raw,rsz in secs:
        if va<=r<va+max(vsz,rsz): return r-va+raw
imp_rva = dd[1][0]
o = rva2off(imp_rva)
while True:
    oft, _, _, name_rva, ft = struct.unpack_from('<IIIII', d, o)
    if name_rva==0: break
    no = rva2off(name_rva); dll = d[no:d.index(b'\0',no)].decode()
    names=[]
    t = rva2off(oft or ft)
    while True:
        v = struct.unpack_from('<Q', d, t)[0]
        if v==0: break
        if v>>63: names.append(f'#{v&0xffff}')
        else:
            h=rva2off(v&0x7fffffff); names.append(d[h+2:d.index(b'\0',h+2)].decode())
        t+=8
    print(f'\n[{dll}] {len(names)}: ' + ', '.join(names[:400]))
    o+=20
