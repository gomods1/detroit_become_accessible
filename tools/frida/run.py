"""Attach to the running game and run a Frida script; prints send() messages. Usage: run.py script.js [seconds]"""
import frida, sys, time, json
s = frida.attach('DetroitBecomeHuman.exe')
sc = s.create_script(open(sys.argv[1], encoding='utf-8').read())
def on(m, d):
    print(json.dumps(m.get('payload', m), ensure_ascii=False) if m['type']=='send' else m, flush=True)
sc.on('message', on); sc.load()
time.sleep(float(sys.argv[2]) if len(sys.argv) > 2 else 3)
sc.unload(); s.detach()
