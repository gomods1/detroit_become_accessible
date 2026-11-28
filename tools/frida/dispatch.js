// Log the AS3->C++ binding dispatcher (exe+0xbc9340): id, and dump of the args block.
const base = Process.getModuleByName('DetroitBecomeHuman.exe').base;
Interceptor.attach(base.add(0xbc9340), {
  onEnter(a) {
    const id = a[1].toInt32();
    const args = a[2];
    let s = '';
    try { s = hexdump(args, {length: 0x60, header: false, ansi: false}); } catch (e) { s = 'ERR ' + e; }
    let str = '';
    try { const t = args.add(0x18).readU32(); const p = (t >> 6 & 1) ? args.add(0x20).readPointer().readPointer() : args.add(0x20).readPointer(); str = p.readUtf8String(); } catch (e) { str = '?' + e; }
    send({id, self: a[0], args, str, ret: this.returnAddress.sub(base), dump: s});
  }
});
send('hooked');
