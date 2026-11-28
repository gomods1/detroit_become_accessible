"""Parse LOCALIZ_ tables (BigFile class 0x3f8). Layout (verified 2026-11-24 on obj 0x9bf):
'LOCALIZ_' u32 ver(6, or 5 + 1 pad byte) u32 size u32 nlang; per lang: u8 flag, u32 len + ascii lang code, u32 count,
count * (u32 klen, key ascii, u32 tbytes, UTF-16LE text, u32 flags), then u32 trailer (0 seen)."""
import sys, struct, json, os, collections
sys.path.insert(0, os.path.dirname(__file__))
from bigfile import BigFile, payload

def parse(u):
    out = []
    pos = 0
    while True:
        p = u.find(b'LOCALIZ_', pos)
        if p < 0: break
        p += 8
        ver, size = struct.unpack_from('<II', u, p); p += 8
        if ver == 5: p += 1           # v5 has one extra byte before nlang (seen on obj 0x31d)
        nl, = struct.unpack_from('<I', u, p); p += 4
        tables = {}; links = {}
        for _ in range(nl):
            flag = u[p]; p += 1
            ll, = struct.unpack_from('<I', u, p); p += 4
            lang = u[p:p+ll].decode(); p += ll
            cnt, = struct.unpack_from('<I', u, p); p += 4
            t = {}
            for _ in range(cnt):
                kl, = struct.unpack_from('<I', u, p); p += 4
                key = u[p:p+kl].decode('latin-1'); p += kl
                tl, = struct.unpack_from('<I', u, p); p += 4
                txt = u[p:p+tl].decode('utf-16le', 'replace'); p += tl
                fl, = struct.unpack_from('<I', u, p); p += 4
                t[key] = (txt, fl)
            tr, = struct.unpack_from('<I', u, p); p += 4
            for _ in range(tr):   # sound links: key, u8 has; if has: u8, u32 cls, u32 oid
                kl, = struct.unpack_from('<I', u, p); p += 4
                key = u[p:p+kl].decode('latin-1'); p += kl
                has = u[p]; p += 1          # 0 for text-only languages (e.g. DUT): no voice link
                if has:
                    b2, cls, oid = struct.unpack_from('<BII', u, p); p += 9
                    links[key] = (cls, oid)
            tables[lang] = t
        tables['_links'] = links; out.append(tables)
        pos = p
    return out

if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    b = BigFile()
    outdir = sys.argv[1] if len(sys.argv) > 1 else 'extract/loc'
    os.makedirs(outdir, exist_ok=True)
    langs = collections.Counter(); nkeys = 0; fail = 0
    allk = {}
    for e in b.by_class(0x3f8):
        try: u = payload(b.read(e)); tabs = parse(u)
        except Exception as x:
            fail += 1; print('FAIL', e, x); continue
        for tables in tabs:
            for lang, t in tables.items():
                if lang == '_links': continue
                langs[lang] += len(t)
                d = allk.setdefault(lang, {})
                for k, (txt, fl) in t.items(): d[k] = txt
    for lang, d in allk.items():
        json.dump(d, open(f'{outdir}/{lang}.json', 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    print('fail', fail, 'langs', dict(langs))
