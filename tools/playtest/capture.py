"""Scene capture for authoring descriptions (mod/scenes/*.txt): while the game runs, follow the mod log and grab a
screenshot (1280x720) at every subtitle line, scene/HUD event, story cinematic clip (three frames over 3.5 s;
ambient loops of extras are skipped) and every N seconds without one, into
shots/capture/<chapter>/ with index.tsv (time, file, chapter, event, text). Run in the background while playing a
chapter WITHOUT skipping cutscenes; then read index.tsv + images and write descriptions anchored to the subtitle keys
(python -I tools/scenes.py find "<line>" SPA gives the key).

  python tools/playtest/capture.py [seconds=1800] [idle_interval=6]
Only captures while the game window is in front (never steals focus)."""
import ctypes, ctypes.wintypes as W, os, re, sys, time
from PIL import ImageGrab

LOG = r'S:\steam\steamapps\common\Detroit Become Human\dbh_access\DetroitAccess.log'
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
u = ctypes.windll.user32
u.SetProcessDPIAware()

PATTERNS = [
    (re.compile(r"\] subtitle: (.*)"), 'sub'),
    (re.compile(r"scenes: chapter (\w+) (?:loaded|started)"), 'chapter'),
    (re.compile(r"Spoke \(event\): (.*)"), 'event'),
    (re.compile(r"choices: (.*)"), 'choice'),
    (re.compile(r"scenes: sequence (?!SEQ:)(.*)"), 'seq'),  # every cinematic clip, wordless ones too
    (re.compile(r"scenes: video (?!VID:)(.*)"), 'video'),  # a video starts playing (TV channels, screens)
]


STORY_SEQ = re.compile(r'\d{4}[A-Z]*_')  # 01C's scripts carry no chapter letter (0101_s...)


def grab(path):
    h = u.FindWindowW('Renderer', 'Detroit: Become Human')
    if not h or u.GetForegroundWindow() != h:
        return False
    r = W.RECT(); u.GetClientRect(h, ctypes.byref(r))
    pt = W.POINT(0, 0); u.ClientToScreen(h, ctypes.byref(pt))
    img = ImageGrab.grab(bbox=(pt.x, pt.y, pt.x + r.right, pt.y + r.bottom), all_screens=True)
    img.thumbnail((1280, 720))
    img.save(path, quality=70)
    return True


def main():
    dur = float(sys.argv[1]) if len(sys.argv) > 1 else 1800
    idle = float(sys.argv[2]) if len(sys.argv) > 2 else 6
    chapter = 'unknown'
    f = open(LOG, encoding='utf-8', errors='replace')
    for line in f:  # current chapter from what is already logged
        m = PATTERNS[1][0].search(line)
        if m: chapter = m.group(1)
    end, last, n = time.time() + dur, time.time(), 0
    later = []  # (due, kind, text): follow-up frames of a story cinematic
    while time.time() < end:
        due = [x for x in later if x[0] <= time.time()]
        if due:
            later = [x for x in later if x[0] > time.time()]
            ev = due[0][1:]
            line = ''
        else:
            line = f.readline()
        if not line:
            # The game recreates the log at each launch: reopen it when it got shorter than our read position.
            try:
                if os.path.getsize(LOG) < f.tell():
                    f.close()
                    f = open(LOG, encoding='utf-8', errors='replace')
                    continue
            except OSError:
                pass
        if not due:
            ev = None
        if line:
            for rx, kind in PATTERNS:
                m = rx.search(line)
                if m:
                    ev = (kind, m.group(1))
                    break
            if not ev:
                continue
            if ev[0] == 'chapter':
                chapter = ev[1]
            if ev[0] == 'seq':
                # Story cinematics are prefixed with their chapter code ("0501M_sTrainIntro/..."); the rest are
                # ambient loops of extras (CARL_..., JERICHO_...): no frame. A story clip gets a short burst.
                if not STORY_SEQ.match(ev[1]):
                    continue
                later += [(time.time() + 1.5, 'seq+', ev[1]), (time.time() + 3.5, 'seq+', ev[1])]
        elif due:
            pass
        elif time.time() - last >= idle:
            ev = ('idle', '')
        else:
            time.sleep(0.2)
            continue
        d = os.path.join(ROOT, 'shots', 'capture', chapter)
        os.makedirs(d, exist_ok=True)
        stamp = time.strftime('%H%M%S')
        name = f'{stamp}_{n:04d}.jpg'
        if grab(os.path.join(d, name)):
            n += 1
            last = time.time()
            with open(os.path.join(d, 'index.tsv'), 'a', encoding='utf-8') as idx:
                idx.write(f'{stamp}\t{name}\t{chapter}\t{ev[0]}\t{ev[1]}\n')
        else:
            last = time.time()


if __name__ == '__main__':
    main()
