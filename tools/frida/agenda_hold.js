// Test: send a script message from native code, the way the scripts' MESSAGE_SERVICE.DispatchMessage does
// (FUN_1404509c0: key string -> lookup FUN_14059b910(service+0x128, key) -> fire FUN_14059b770(rec, &DAT_142b1a938, 0)
// -> refcount -1 -> release FUN_14059bae0). When a sequence named HOLD_SEQ starts, PAUSE is sent on the game thread
// (inside the clock tick FUN_1405c6010); RESUME HOLD_S seconds later. Script messages are logged (FUN_1404509c0).
const HOLD_SEQ = 'HankAgendaD', PAUSE = 'HANK.AGENDA.PAUSE', RESUME = 'HANK.AGENDA.RESUME', HOLD_S = 60;
const base = Process.getModuleByName('DetroitBecomeHuman.exe').base;
const getSvc = new NativeFunction(base.add(0x4368c0), 'pointer', ['pointer', 'pointer', 'pointer', 'pointer']);
const lookup = new NativeFunction(base.add(0x59b910), 'pointer', ['pointer', 'pointer']);
const fire = new NativeFunction(base.add(0x59b770), 'pointer', ['pointer', 'pointer', 'pointer']);
const release = new NativeFunction(base.add(0x59bae0), 'uint64', ['pointer', 'pointer']);
const resolve = new NativeFunction(base.add(0x579250), 'pointer', ['pointer', 'int', 'uint', 'int', 'int']);
const resolve2 = new NativeFunction(base.add(0x578f50), 'pointer', []);
function dispatch(name) {
  const svc = getSvc(NULL, NULL, NULL, NULL);
  if (svc.isNull()) return 'no service';
  const s = Memory.allocUtf8String(name), key = Memory.alloc(0x50);
  key.writePointer(s); key.add(0x48).writeU32(name.length); key.add(0x4c).writeU32(0);
  const rec = lookup(svc.add(0x128), key);
  if (rec.isNull()) return 'no listener';
  fire(rec, base.add(0x2b1a938), NULL);
  rec.add(0x90).writeS32(rec.add(0x90).readS32() - 1);
  release(svc.add(0x128), rec);
  return 'sent';
}
function qstr(p) {
  try { const s = p.readPointer(); if (s.isNull()) return ''; const c = s.readPointer(); return c.isNull() ? '' : c.readCString(); }
  catch (e) { return '?'; }
}
const pending = [];
Interceptor.attach(base.add(0x4509c0), {
  onEnter(a) {
    try {
      const k = a[1].add(0x40).readPointer().add(0x10);
      send({ t: Date.now() % 1000000, script_msg: k.readPointer().readCString() });
    } catch (e) { send({ err: 'msg ' + e }); }
  }
});
Interceptor.attach(base.add(0x715ce0), {
  onEnter(a) {
    try {
      const ev = a[2].readCString(), h = a[1].readPointer(), flags = h.readU32();
      let obj;
      if (((flags >>> 29) & 1) === 0) obj = resolve(h, 0, base.add(0x1e9d6c4).readU32(), 0, 0);
      else { obj = h.add(0x30).readPointer(); if (obj.isNull()) obj = resolve2(); }
      const seq = qstr(obj.add(0x1b8).readPointer().add(0x10).readPointer().add(0x20));
      if (seq.indexOf('HankAgenda') >= 0 || seq.indexOf('HankLeave') >= 0) send({ t: Date.now() % 1000000, ev, seq });
      if (seq.indexOf(HOLD_SEQ) >= 0 && ev === 'StartMovie') {
        pending.push({ at: Date.now() + 500, msg: PAUSE });
        pending.push({ at: Date.now() + 500 + HOLD_S * 1000, msg: RESUME });
      }
    } catch (e) { send({ err: String(e) }); }
  }
});
Interceptor.attach(base.add(0x5c6010), {
  onEnter() {
    const now = Date.now();
    while (pending.length && pending[0].at <= now) {
      const p = pending.shift();
      let r;
      try { r = dispatch(p.msg); } catch (e) { r = 'error ' + e; }
      send({ t: now % 1000000, dispatched: p.msg, result: r });
    }
  }
});
send({ ready: true });
