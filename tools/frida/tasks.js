// HUD task list (objectives): FUN_140b72060(hud) walks the tasks of *(hud+0x1e8) and pushes a task's pending
// "unlock text" (+0x2ea set) to MP_TASK_LIST. Count its calls and dump each task (id, state, flags, text slot).
const base = Process.getModuleByName('DetroitBecomeHuman.exe').base;
let calls = 0, hud = null;
Interceptor.attach(base.add(0xb72060), { onEnter(a) { calls++; hud = a[0]; } });
function str(p) {
  // QD string object: try a char* at +0 and inline text
  try { const s = p.readPointer().readUtf8String(96); if (s && /^[\x20-\x7e]+$/.test(s)) return 'ptr:' + s; } catch (e) {}
  try { const s = p.readUtf8String(64); if (s) return 'inl:' + s; } catch (e) {}
  return '?';
}
setTimeout(() => {
  const out = { calls, hud: hud ? hud.toString() : null, tasks: [] };
  if (hud) {
    const list = hud.add(0x1e8).readPointer();
    out.list = list.toString();
    if (!list.isNull()) {
      out.listState = list.add(8).readS32();
      const v = list.add(0xe8).readPointer(), n = list.add(0xf0).readU32() >> 1;
      out.n = n;
      for (let i = 0; i < n && i < 16; i++) {
        const t = v.add(i * 8).readPointer();
        const st = t.add(0xf0).readS32();
        out.tasks.push({ t: t.toString(), id: t.add(0xe0).readS32(), state: st,
          f2e9: t.add(0x2e9).readU8(), f2ea: t.add(0x2ea).readU8(), f2eb: t.add(0x2eb).readU8(),
          def: str(t.add(0x28)), slot: str(t.add(0xf8 + st * 0x50)), shown: str(t.add(0x298)) });
      }
    }
  }
  send(out);
}, 3000);
