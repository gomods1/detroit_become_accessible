"""Player stand-in for prompt chains: follows the mod's spoken instructions with the keys they name (never the
mouse), the way a blind player acts on what the mod says. Stops at a choice, "Tienes el control" or after `secs`.
  python tools/playtest/follow.py [secs=120]
"flecha X" -> arrow X, "pulsa Intro" / "mantén ..." -> Enter, "pulsa K" (one letter) -> K held 1.5 s."""
import os, re, subprocess, sys, time

LOG = r'S:\steam\steamapps\common\Detroit Become Human\dbh_access\DetroitAccess.log'
KEYS = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'keys.py')
ARROWS = {'arriba': 'up', 'abajo': 'down', 'izquierda': 'left', 'derecha': 'right'}


def key_for(said):
    m = re.search(r'flecha (arriba|abajo|izquierda|derecha)', said)
    if m: return ARROWS[m.group(1)]
    if 'pulsa Intro' in said or re.search(r'\bmantén\b', said): return 'enter'
    m = re.search(r'pulsa ([A-Z]) repetidamente', said)
    if m: return ' '.join([m.group(1).lower() + ':40'] * 14)
    m = re.search(r'pulsa ([A-Z])\b', said)
    if m: return m.group(1).lower() + ':1500'
    return None


def main():
    secs = float(sys.argv[1]) if len(sys.argv) > 1 else 120
    f = open(LOG, encoding='utf-8', errors='replace')
    f.seek(0, 2)
    end = time.time() + secs
    while time.time() < end:
        line = f.readline()
        if not line:
            subprocess.run([sys.executable, KEYS], capture_output=True)  # keep the game in front
            time.sleep(0.3)
            continue
        if 'Spoke' not in line and 'subtitle' not in line: continue
        print(line.rstrip()[:200], flush=True)
        said = line.split('Spoke (event): ', 1)[-1] if 'Spoke (event): ' in line else ''
        if 'Tienes el control' in line or re.match(r'1: ', said): return
        k = key_for(said) if said and len(said) < 110 else None  # prompts are short; tutorials name keys too
        if k:
            time.sleep(0.5)
            print('>>>', k, flush=True)
            subprocess.run([sys.executable, KEYS] + k.split(), capture_output=True)


if __name__ == '__main__':
    main()
