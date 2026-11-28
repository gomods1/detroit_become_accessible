const base = Process.getModuleByName('DetroitBecomeHuman.exe').base;
function rva(p) { return '0x' + p.sub(base).toString(16); }
let seen = {};
Interceptor.attach(base.add(0xe8b340), { onLeave(r) {
  const k = r.toString(); if (seen[k]) return; seen[k] = 1;
  try { const h = r.add(0x248).readPointer(); const vt = r.readPointer();
    send('movie ' + r + ' vt ' + rva(vt) + ' handler ' + h + (h.isNull() ? '' : ' hvt ' + rva(h.readPointer()) + ' cb ' + rva(h.readPointer().add(8).readPointer())));
  } catch (e) { send('err ' + e); }
}});
