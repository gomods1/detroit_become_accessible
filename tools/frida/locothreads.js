// Which threads call the locomotion getter (0xc60f50) and the go-to submit (0xc616e0); read-only, short.
const base = Process.getModuleByName('DetroitBecomeHuman.exe').base;
const c = {};
for (const [name, rva] of [['getLoco', 0xc60f50], ['submit', 0xc616e0], ['status', 0x75c810], ['getNode', 0x8b11e0]]) {
  Interceptor.attach(base.add(rva), { onEnter() { const k = name + ' tid ' + Process.getCurrentThreadId(); c[k] = (c[k] || 0) + 1; } });
}
setTimeout(() => send(c), 4000);
