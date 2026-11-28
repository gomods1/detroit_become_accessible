"""Quantic Dream BigFile reader for Detroit: Become Human (PC, Steam build exe sha256 ecf52321...).
Index format (verified 2026-11-24 by parsing BigFile_PC.idx; all 373748 entries fit exactly):
  big-endian. 'QUANTICDREAMTABINDEX' + u32 0x12 + padding, u32 count at 0x65, entries at 0x69, 28 bytes each:
  classId, one(=1), objId, offset, size, size2, fileIdx  (fileIdx 0 -> .dat, n -> .dNN)
"""
import struct, os, sys
GAME = os.environ.get('DBH_GAME', r"S:\steam\steamapps\common\Detroit Become Human")

class Entry:
    __slots__ = ('cls','one','oid','off','size','size2','fidx')
    def __init__(s, t): s.cls,s.one,s.oid,s.off,s.size,s.size2,s.fidx = t
    def __repr__(s): return f'<{s.cls:#x}:{s.oid:#x} f{s.fidx} @{s.off:#x} {s.size:#x}/{s.size2:#x}>'

class BigFile:
    def __init__(self, game=GAME):
        self.game = game
        d = open(os.path.join(game,'BigFile_PC.idx'),'rb').read()
        n = struct.unpack_from('>I', d, 0x65)[0]
        self.entries = [Entry(struct.unpack_from('>7I', d, 0x69+28*i)) for i in range(n)]
        self._fh = {}
    def path(self, fidx):
        return os.path.join(self.game, 'BigFile_PC.dat' if fidx == 0 else f'BigFile_PC.d{fidx:02d}')
    def read(self, e, n=None):
        f = self._fh.get(e.fidx) or self._fh.setdefault(e.fidx, open(self.path(e.fidx),'rb'))
        f.seek(e.off); return f.read(e.size if n is None else min(n, e.size))
    def by_class(self, cls): return [e for e in self.entries if e.cls == cls]

if __name__ == '__main__':
    import collections
    b = BigFile()
    c = collections.Counter(e.cls for e in b.entries)
    for cls, cnt in sorted(c.items()):
        es = b.by_class(cls); e = es[len(es)//2]
        data = b.read(e, 48)
        tot = sum(x.size for x in es)
        print(f'{cls:#06x} n={cnt:6d} total={tot/1e6:9.1f}MB  sample {e}  {data.hex()}')

import zlib
def unsegs(data):
    """'segs' container (LE): magic, u16 ver, u16 n, u32 fullsize, u32 zsize, n*(u16 zsz, u16 sz, u32 off1).
    Chunk data base = (16+8n) rounded up to 16; chunk i at base+off1-1; zlib streams; 0 means 65536.
    A chunk with zsz==sz is stored raw. Verified on class 0x1d obj 0xb14 (2026-11-24)."""
    assert data[:4] == b'segs', data[:4]
    ver, n, full, zs = struct.unpack_from('<HHII', data, 4)
    base = (16 + 8*n + 15) & ~15
    out = bytearray()
    for i in range(n):
        zsz, sz, off = struct.unpack_from('<HHI', data, 16+8*i)
        zsz = zsz or 65536; sz = sz or 65536
        c = data[base+off-1: base+off-1+zsz]
        out += c if zsz == sz else zlib.decompress(c)
    assert len(out) == full, (len(out), full)
    return bytes(out)

def payload(data):
    """Strip outer segs if present."""
    return unsegs(data) if data[:4] == b'segs' else data
