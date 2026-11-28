// Sequence / cinematic movie events: FUN_140715ce0(twitch, movieHandle*, const char* event) is called on every
// StartMovie / StopMovie (FUN_140824530 / FUN_140825de0) and on action success / failure (FUN_140715bc0); the Twitch
// gate (+0x1ec) is inside it. Names: obj = resolve(*handle); movie name = *(*(*(obj+0x10)+0x20)),
// sequence name = *(*(*(*(obj+0x1b8)+0x10)+0x20)).
const base = Process.getModuleByName('DetroitBecomeHuman.exe').base;
const resolve = new NativeFunction(base.add(0x579250), 'pointer', ['pointer', 'int', 'uint', 'int', 'int']);
const resolve2 = new NativeFunction(base.add(0x578f50), 'pointer', []);
function qstr(p) {
  try {
    const s = p.readPointer();
    if (s.isNull()) return '';
    const c = s.readPointer();
    return c.isNull() ? '' : c.readCString();
  } catch (e) { return '?'; }
}
Interceptor.attach(base.add(0x715ce0), {
  onEnter(a) {
    try {
      const ev = a[2].readCString();
      const h = a[1].readPointer();
      const flags = h.readU32();
      let obj;
      if (((flags >>> 29) & 1) === 0) obj = resolve(h, 0, base.add(0x1e9d6c4).readU32(), 0, 0);
      else { obj = h.add(0x30).readPointer(); if (obj.isNull()) obj = resolve2(); }
      const movie = qstr(obj.add(0x10).readPointer().add(0x20));
      const seq = qstr(obj.add(0x1b8).readPointer().add(0x10).readPointer().add(0x20));
      send({ t: Date.now() % 1000000, ev, seq, movie });
    } catch (e) { send({ err: String(e) }); }
  }
});
