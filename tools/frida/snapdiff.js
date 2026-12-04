// Watch objects for changes: ROOTS and the heap objects they point to (first 0x400 bytes, one level) are snapshotted
// every 500 ms; every byte range that changes is reported with the time (to find a flag the game sets, e.g. a sequence
// paused by its controller). Usage: edit ROOTS, python tools/frida/run.py tools/frida/snapdiff.js 60
const ROOTS = '0xcbfc8040,0xcb0468a0,0xce3c3f20'.split(',').map(s => ptr(s));
const SPAN = 0x400;
const regions = [];
function addRegion(label, p) {
  if (regions.some(r => r.p.equals(p))) return;
  try { regions.push({ label, p, last: new Uint8Array(p.readByteArray(SPAN)), noisy: new Set() }); } catch (e) { }
}
for (const r of ROOTS) {
  addRegion('root ' + r, r);
  for (let off = 0; off < SPAN; off += 8) {
    try {
      const q = r.add(off).readPointer(), v = q.toString();
      if (q.compare(ptr('0x10000000')) > 0 && q.compare(ptr('0x7ff000000000')) < 0 && !v.startsWith('0x7ff'))
        addRegion(`${r}+0x${off.toString(16)}`, q);
    } catch (e) { }
  }
}
send({ regions: regions.length });
let tick = 0;
setInterval(() => {
  tick++;
  for (const w of regions) {
    let cur;
    try { cur = new Uint8Array(w.p.readByteArray(SPAN)); } catch (e) { continue; }
    const ch = [];
    for (let i = 0; i < SPAN; i += 4) {
      let diff = false;
      for (let j = 0; j < 4; j++) diff = diff || cur[i + j] !== w.last[i + j];
      if (!diff) continue;
      if (tick <= 6) { w.noisy.add(i); continue; }  // first 3 s: learn the fields that change all the time
      if (w.noisy.has(i)) continue;
      const dv = new DataView(cur.buffer), ov = new DataView(w.last.buffer);
      ch.push(`+0x${i.toString(16)}: ${ov.getUint32(i, true).toString(16)} -> ${dv.getUint32(i, true).toString(16)}`);
    }
    if (ch.length) send({ t: Date.now() % 1000000, label: w.label, p: w.p.toString(), ch });
    w.last = cur;
  }
}, 500);
