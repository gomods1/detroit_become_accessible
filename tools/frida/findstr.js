// Scan readable memory for a key (ASCII) and its display text (UTF-16 + UTF-8). Prints hit addresses + module.
function hexOf(s, wide){ let o=[]; for (const c of s){ const n=c.charCodeAt(0); o.push(('0'+(n&0xff).toString(16)).slice(-2)); if(wide) o.push('00'); } return o.join(' '); }
const targets = [['GUI_PRIVACY_POLICY_SCREEN_ACCEPT',false],['ACCEPT AND CONTINUE',true],['ACCEPT AND CONTINUE',false]];
const ranges = Process.enumerateRanges({protection:'r--', coalesce:true});
for (const [s,w] of targets){
  let hits=[];
  for (const r of ranges){ try { for (const m of Memory.scanSync(r.base, r.size, hexOf(s,w))) hits.push(m.address); } catch(e){} }
  send({s, w, n:hits.length, hits: hits.slice(0,20).map(a=>{const m=Process.findModuleByAddress(a); return a+(m?' '+m.name:'')})});
}
