// Count calls to each slot of the MovieImpl vtable (exe+0x1a06e78) for a few seconds; finds per-frame methods.
const base = Process.getModuleByName('DetroitBecomeHuman.exe').base;
const vt = base.add(0x1a06e78);
const counts = {}, seen = {};
for (let i = 1; i < 60; i++) {
  const f = vt.add(i * 8).readPointer();
  const key = f.toString();
  if (seen[key]) continue; seen[key] = 1;
  const rva = '0x' + f.sub(base).toString(16), slot = '0x' + (i * 8).toString(16);
  try {
    Interceptor.attach(f, { onEnter() { const k = slot + ' ' + rva; counts[k] = (counts[k] || 0) + 1; } });
  } catch (e) {}
}
setTimeout(() => send(counts), 2000);
