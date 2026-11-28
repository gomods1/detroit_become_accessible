"""Reactive QTE driver: follows the mod log and answers every new prompt a fixed delay after it is spoken, like a
player reacting to the speech. Default: Enter (the mod's "perform" key). --keys: the named key / arrows, as a player
would ("pulsa D" -> D, "pulsa S repetidamente" -> S about 12 times a second until the prompt ends or another one
appears, "mueve hacia abajo" -> Down). Keys go straight through SendInput (no process per press).
  python tools/playtest/qte.py [seconds=120] [delay_ms=500] [--choice N] [--keys] [--stop-on-marker]
--stop-on-marker leaves Kara's planning view to the tester. Prints what it reacted to."""
import os, re, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import keys  # noqa: E402  (tools/playtest/keys.py)

LOG = r'S:\steam\steamapps\common\Detroit Become Human\dbh_access\DetroitAccess.log'
args = [a for a in sys.argv[1:] if not a.startswith('--')]
dur = float(args[0]) if args else 120
delay = float(args[1]) / 1000 if len(args) > 1 else 0.5
choice = sys.argv[sys.argv.index('--choice') + 1] if '--choice' in sys.argv else None
keys_mode = '--keys' in sys.argv
stop_marker = '--stop-on-marker' in sys.argv
ARROWS = {'arriba': ['up'], 'abajo': ['down'], 'izquierda': ['left'], 'derecha': ['right'],
          'arriba a la derecha': ['up', 'right'], 'arriba a la izquierda': ['up', 'left'],
          'abajo a la derecha': ['down', 'right'], 'abajo a la izquierda': ['down', 'left']}

mash_stop = threading.Event()


def tap(names, hold=0.06):
    if not keys.is_front():
        return
    for n in names:
        keys.send(n, False)
    time.sleep(hold)
    for n in reversed(names):
        keys.send(n, True)


def mash(key):
    mash_stop.clear()
    end = time.time() + 6
    while not mash_stop.is_set() and time.time() < end:
        tap([key], 0.035)
        time.sleep(0.045)


def answer(text):
    mash_stop.set()  # a new prompt ends any mashing
    m = re.search(r'pulsa (\w)\b repetidamente', text)
    if m:
        threading.Thread(target=mash, args=(m.group(1).lower(),), daemon=True).start()
        return 'mash ' + m.group(1)
    m = re.search(r'pulsa (\w)\b', text)
    if m and len(m.group(1)) == 1:
        tap([m.group(1).lower()])
        return 'key ' + m.group(1)
    m = re.search(r'mueve hacia (.+)$', text)
    if m and m.group(1) in ARROWS:
        tap(ARROWS[m.group(1)], 0.15)
        return 'arrow ' + m.group(1)
    tap(['enter'])
    return 'enter'


PROMPT = re.compile(r"\] prompt [0-9A-F]+: '(.*)' \(key")
ENDED = re.compile(r"\] i(win|lose) ")
CHOICE = re.compile(r"choices: \d+ read")
f = open(LOG, encoding='utf-8', errors='replace')
f.seek(0, 2)
end = time.time() + dur
last_labelled = 0.0
while time.time() < end:
    line = f.readline()
    if not line:
        time.sleep(0.02)
        continue
    if stop_marker and 'El tiempo se detiene' in line:
        print('marker view: stopping', flush=True)
        break
    if ENDED.search(line):
        mash_stop.set()
    m = PROMPT.search(line)
    # Two labelled prompts at once are a choice ("ABRIR LA PUERTA, pulsa D" / "CORRER AL JARDÍN, pulsa S"): take the first.
    if m and ', pulsa' in m.group(1) and time.time() - last_labelled < 1.0:
        print(time.strftime('%H:%M:%S'), 'skip (choice taken)', m.group(1), flush=True)
        continue
    if m and 'mira' not in m.group(1):
        if ', pulsa' in m.group(1):
            last_labelled = time.time()
        time.sleep(delay)
        how = answer(m.group(1)) if keys_mode else (tap(['enter']) or 'enter')
        print(time.strftime('%H:%M:%S'), how, 'for', m.group(1), flush=True)
    elif choice and CHOICE.search(line):
        time.sleep(1.5)
        tap([choice])
        print(time.strftime('%H:%M:%S'), 'choice', choice, flush=True)
    if 'Spoke (event)' in line or 'subtitle:' in line or 'perform:' in line:
        print(line.rstrip()[:160], flush=True)
mash_stop.set()
