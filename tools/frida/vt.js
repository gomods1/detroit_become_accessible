const base = Process.getModuleByName('DetroitBecomeHuman.exe').base;
const oi = ptr("0x92ce5300");
const vt = oi.readPointer();
let out = ['vt ' + vt.sub(base)];
for (let i = 0; i < 24; i++) out.push(i + ' ' + (vt.add(i*8).readPointer().sub(base)));
send(out.join('\n'));
