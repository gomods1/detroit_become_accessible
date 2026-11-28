"""Follow the mod log like a listening player: print spoken lines / subtitles / choices as they come, and return as
soon as one needs an answer (a choice list, a prompt) or nothing new is spoken for IDLE seconds.

  python tools/playtest/watch.py [max_seconds=60] [idle=20] [stop_regex]
Default stop: a choice list is read ("choices: N read") or an event prompt is spoken. Exit code 0 = stopped on the
regex, 1 = idle / timeout."""
import os, re, sys, time

LOG = r'S:\steam\steamapps\common\Detroit Become Human\dbh_access\DetroitAccess.log'
SHOW = re.compile(r'Spoke|subtitle:|choices: \d+ read|scenes: sequence SEQ|objective')
STOP = re.compile(sys.argv[3] if len(sys.argv) > 3 else
                  r'choices: \d+ read|Spoke \(event\): .*(, (mantén|pulsa|mueve|gira|sacude)|^[A-ZÁÉÍÓÚÑ ]+$)')
maxs = float(sys.argv[1]) if len(sys.argv) > 1 else 60
idle = float(sys.argv[2]) if len(sys.argv) > 2 else 20
sys.stdout.reconfigure(encoding='utf-8')
f = open(LOG, encoding='utf-8', errors='replace')
f.seek(0, os.SEEK_END)
t0 = last = time.time()
while time.time() - t0 < maxs and time.time() - last < idle:
    line = f.readline()
    if not line:
        time.sleep(0.2)
        continue
    if SHOW.search(line):
        print(line.rstrip()[:240], flush=True)
        last = time.time()
        if STOP.search(line):
            sys.exit(0)
sys.exit(1)
