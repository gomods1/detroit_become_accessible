// Discover the ExternalInterface handler (movie+0x248, vtable+8) and log calls: name, arg types, ObjectInterface vtable.
const base = Process.getModuleByName('DetroitBecomeHuman.exe').base;
const getMovie = new NativeFunction(base.add(0xe8b340), 'pointer', ['pointer']);
let hooked = {};
function rva(p) { return '0x' + p.sub(base).toString(16); }
Interceptor.attach(base.add(0xef96d0), {
  onEnter(a) {
    const mv = getMovie(a[0].add(0x30).readPointer());
    const h = mv.add(0x248).readPointer();
    if (h.isNull()) return;
    const cb = h.readPointer().add(8).readPointer();
    const k = cb.toString();
    if (hooked[k]) return;
    hooked[k] = true;
    send('handler vt ' + rva(h.readPointer()) + ' cb ' + rva(cb));
    Interceptor.attach(cb, {
      onEnter(b) {
        const name = b[2].isNull() ? '(null)' : b[2].readUtf8String();
        const n = b[4].toInt32(); let args = [];
        for (let i = 0; i < n && i < 6; i++) {
          const v = b[3].add(i * 0x30); const t = v.add(0x18).readU32();
          let d = 'T' + t.toString(16);
          const oi = v.add(0x10).readPointer();
          if ((t & 0x8f) >= 8 && !oi.isNull()) d += ' oivt=' + rva(oi.readPointer());
          if ((t & 0x0f) == 6) { try { const sp = (t & 0x40) ? v.add(0x20).readPointer().readPointer() : v.add(0x20).readPointer(); d += ' "' + sp.readUtf8String() + '"'; } catch (e) {} }
          args.push(d);
        }
        send(name + ' (' + args.join(', ') + ') movie=' + b[1]);
      }
    });
  }
});
send('hooked');
