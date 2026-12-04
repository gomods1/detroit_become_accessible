// Find a sequence's own clock: hooks the sequence event (FUN_140715ce0, see seqevents.js) and, for sequences whose
// name contains MATCH, snapshots the clip object (obj) and the sequence instance (*(obj+0x1b8)) once a second and
// reports the offsets whose float / double / u32 value grows steadily (a playback time). Usage:
//   python tools/frida/run.py tools/frida/seqclock.js 300   (edit MATCH first)
const MATCH = 'HankAgenda';
const SPAN = 0x800;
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
const watched = [];  // {label, ptr, snaps: [ArrayBuffer], t: [ms]}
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
      const seqObj = obj.add(0x1b8).readPointer();
      const seq = qstr(seqObj.add(0x10).readPointer().add(0x20));
      send({ t: Date.now() % 1000000, ev, seq, movie, obj: obj.toString(), seqObj: seqObj.toString(), h: h.toString() });
      if (seq.indexOf(MATCH) >= 0 && ev.indexOf('Start') >= 0) {
        for (const [lab, p] of [['clip ' + seq + '/' + movie, obj], ['seq ' + seq, seqObj]])
          if (!watched.some(w => w.ptr.equals(p))) watched.push({ label: lab, ptr: p, snaps: [], t: [] });
      }
    } catch (e) { send({ err: String(e) }); }
  }
});
function analyse(w) {
  const n = w.snaps.length;
  if (n < 5) return;
  const out = [];
  const views = w.snaps.map(b => new DataView(b));
  for (let off = 0; off + 8 <= SPAN; off += 4) {
    for (const kind of ['f32', 'f64', 'u32']) {
      if (kind === 'f64' && off % 8) continue;
      const vals = views.map(v => kind === 'f32' ? v.getFloat32(off, true) : kind === 'f64' ? v.getFloat64(off, true)
                                                                               : v.getUint32(off, true));
      if (vals.some(x => !isFinite(x))) continue;
      const d = [];
      for (let i = 1; i < n; i++) d.push((vals[i] - vals[i - 1]) / ((w.t[i] - w.t[i - 1]) / 1000));
      if (d.every(x => x > 0.2 && x < 5000) || d.every(x => x < -0.2 && x > -5000)) {
        const mean = d.reduce((s, x) => s + x, 0) / d.length;
        if (d.every(x => Math.abs(x - mean) < Math.abs(mean) * 0.5))
          out.push(`${kind}@0x${off.toString(16)} rate ${mean.toFixed(3)}/s last ${vals[n - 1]}`);
      }
    }
  }
  send({ label: w.label, ptr: w.ptr.toString(), samples: n, clocks: out });
}
let tick = 0;
setInterval(() => {
  tick++;
  for (const w of watched) {
    try {
      w.snaps.push(w.ptr.readByteArray(SPAN));
      w.t.push(Date.now());
      if (w.snaps.length > 8) { w.snaps.shift(); w.t.shift(); }
    } catch (e) { }
    if (tick % 8 === 0) analyse(w);
  }
}, 1000);
