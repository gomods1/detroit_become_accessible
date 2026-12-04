// Find an advancing clock near given objects: ROOTS (addresses) and every heap pointer in their first DEPTH_SPAN bytes
// (one level) are snapshotted every second for SAMPLES s; offsets whose f32 / f64 / u32 grow steadily are reported.
// Usage: edit ROOTS, then python tools/frida/run.py tools/frida/clockscan.js 20
const ROOTS = (globalThis.ROOTS_OVERRIDE || '0xcbfc8040,0xcb0468a0,0xce3c3f20').split(',').map(s => ptr(s));
const DEPTH_SPAN = 0x800, SPAN = 0x800, SAMPLES = 10;
const regions = [];
function addRegion(label, p) {
  if (regions.some(r => r.p.equals(p))) return;
  try { p.readU8(); regions.push({ label, p, snaps: [], t: [] }); } catch (e) { }
}
for (const r of ROOTS) {
  addRegion('root ' + r, r);
  for (let off = 0; off < DEPTH_SPAN; off += 8) {
    try {
      const q = r.add(off).readPointer();
      const v = q.toString();
      if (q.compare(ptr('0x10000000')) > 0 && q.compare(ptr('0x7ff000000000')) < 0 && !v.startsWith('0x7ff'))
        addRegion(`${r}+0x${off.toString(16)} -> ${q}`, q);
    } catch (e) { }
  }
}
send({ regions: regions.length });
function analyse(w) {
  const n = w.snaps.length, out = [];
  const views = w.snaps.map(b => new DataView(b));
  for (let off = 0; off + 8 <= SPAN; off += 4) {
    for (const kind of ['f32', 'f64', 'u32']) {
      if (kind === 'f64' && off % 8) continue;
      const vals = views.map(v => kind === 'f32' ? v.getFloat32(off, true) : kind === 'f64' ? v.getFloat64(off, true)
                                                                               : v.getUint32(off, true));
      if (vals.some(x => !isFinite(x))) continue;
      const d = [];
      for (let i = 1; i < n; i++) d.push((vals[i] - vals[i - 1]) / ((w.t[i] - w.t[i - 1]) / 1000));
      if (d.every(x => x > 0.2 && x < 2e8) || d.every(x => x < -0.2 && x > -2e8)) {
        const mean = d.reduce((s, x) => s + x, 0) / d.length;
        if (d.every(x => Math.abs(x - mean) < Math.abs(mean) * 0.5))
          out.push(`${kind}@0x${off.toString(16)} rate ${mean.toFixed(3)}/s last ${vals[n - 1]}`);
      }
    }
  }
  if (out.length) send({ label: w.label, clocks: out });
}
let k = 0;
const iv = setInterval(() => {
  for (const w of regions) {
    try { w.snaps.push(w.p.readByteArray(SPAN)); w.t.push(Date.now()); } catch (e) { }
  }
  if (++k >= SAMPLES) {
    clearInterval(iv);
    for (const w of regions) if (w.snaps.length === SAMPLES) analyse(w);
    send({ done: true });
  }
}, 1000);
