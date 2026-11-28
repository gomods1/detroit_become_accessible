"""Scene-description authoring tool (see mod/src/features/scenes.h).

  python -I tools/scenes.py anchors          regenerate mod/scenes/anchors.txt from the keys used in mod/scenes/*.txt
  python -I tools/scenes.py script 0301K     dialogue of a scene (ENG, loc-table order) with keys, for authoring
  python -I tools/scenes.py find "text" [L]  loc keys whose text (language L, default ENG) contains "text"
  python -I tools/scenes.py check            descriptions whose key has no text in some language / unknown keys
  python -I tools/scenes.py hash "text"      the runtime hash of a text (debugging)

anchors.txt holds only hashes of the game's texts (no game text ships): one line per text segment and language,
"<hash16> <key> [<chapter scope>]". Subtitles arrive at runtime split at the {*N} cue markers, so every segment is hashed too.
"""
import json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOC = os.path.join(ROOT, 'extract', 'loc')
SCENES = os.path.join(ROOT, 'mod', 'scenes')
LANGS = ['ENG', 'JPN', 'POL', 'RUS', 'FRE', 'ITA', 'GER', 'DUT', 'DAN', 'FIN', 'NOR', 'SWE', 'SPA', 'POR', 'ARA',
         'GRE', 'CZE', 'HUN', 'TUR', 'CRO', 'BRA', 'MEX', 'CHI', 'KOR', 'SCH']


def norm_hash(s):
    """Must match dbha::scenes::Hash (mod/src/features/scenes.cpp)."""
    h = 1469598103934665603
    brace = angle = 0
    for ch in s:
        cp = ord(ch)
        if ch == '{': brace += 1; continue
        if ch == '}': brace = max(0, brace - 1); continue
        if ch == '<': angle += 1; continue
        if ch == '>': angle = max(0, angle - 1); continue
        if brace or angle: continue
        if cp < 0x80:
            if 65 <= cp <= 90: cp += 32
            elif not (97 <= cp <= 122 or 48 <= cp <= 57): continue
        elif cp <= 0xbf or 0x2000 <= cp <= 0x206f or 0x3000 <= cp <= 0x303f or 0xff01 <= cp <= 0xff0f \
                or 0xff1a <= cp <= 0xff20 or cp in (0xd7, 0xf7):
            continue
        elif 0xc0 <= cp <= 0xde: cp += 32
        elif 0x100 <= cp <= 0x17f and not cp & 1: cp += 1
        elif 0x391 <= cp <= 0x3a9 or 0x410 <= cp <= 0x42f: cp += 32
        elif 0x400 <= cp <= 0x40f: cp += 80
        for b in range(4):
            h ^= (cp >> (8 * b)) & 0xff
            h = (h * 1099511628211) & 0xffffffffffffffff
    return h


def segments(text):
    """The whole text and its {*N} cue segments, as the game shows them."""
    out = [text]
    parts = re.split(r'\{\*\d+\}', text)
    if len(parts) > 1:
        out += [p for p in parts if norm_hash(p) != norm_hash('')]
    return out


_loc = {}
def loc(lang):
    if lang not in _loc:
        p = os.path.join(LOC, lang + '.json')
        _loc[lang] = json.load(open(p, encoding='utf-8')) if os.path.exists(p) else {}
    return _loc[lang]


def description_scopes():
    """key -> chapter scope ('' = any chapter). A "[02K]" line scopes the entries after it to chapter 02K ("[]" ends
    the scope): their texts may be shared with other chapters (objectives such as "DON'T MOVE"), since the runtime
    only matches them while that chapter is loaded."""
    scopes = {}
    for f in sorted(os.listdir(SCENES)):
        if f.endswith('.txt') and f != 'anchors.txt':
            scope = ''
            for line in open(os.path.join(SCENES, f), encoding='utf-8-sig'):
                line = line.strip()
                if line.startswith('[') and line.endswith(']'):
                    scope = line[1:-1].strip()
                elif line and not line.startswith('#') and '=' in line:
                    # "KEY|AFTER=text": a variant of KEY's description, used when AFTER (another anchor key, e.g. an
                    # objective) was seen earlier since the load. Both keys need anchors.
                    for k in line.split('=', 1)[0].strip().split('|'):
                        if f == 'ENG.txt' or k not in scopes:
                            scopes[k] = scope
    return scopes


def description_keys():
    return set(description_scopes())


def anchors():
    scopes = description_scopes()
    keys = sorted(k for k in scopes if not k.startswith('@') and not k.startswith('#') and not k.startswith('SEQ:') and not k.startswith('VID:'))
    rows, empty = set(), norm_hash('')
    dropped = 0
    for lang in LANGS:
        t = loc(lang)
        # A text that another key also shows ("Claro." is said by Kara and by Carl) would fire the description in
        # the wrong scene: only texts unique to their key in this language are anchors (seen 2026-11-27, 01MB).
        owners = {}
        for k2, v in t.items():
            if isinstance(v, str):
                for seg in segments(v):
                    owners.setdefault(norm_hash(seg), set()).add(k2)
        for k in keys:
            # "PREFIX*" anchors every loc key starting with PREFIX (e.g. all of Chloe's main-menu lines) to one
            # description; a text shared only by keys of the same pattern is still unique to it.
            members = [k2 for k2 in t if k2.startswith(k[:-1])] if k.endswith('*') else ([k] if k in t else [])
            for m in members:
                for seg in segments(t[m]):
                    h = norm_hash(seg)
                    if h == empty:
                        continue
                    short = 5 if lang in ('JPN', 'JAP', 'CHI', 'SCH', 'KOR') else 12  # CJK: fewer, denser chars
                    own = owners.get(h, ())
                    unique = len(own) <= 1 or (k.endswith('*') and all(o.startswith(k[:-1]) for o in own))                         or bool(scopes[k])
                    # Chapter-scoped keys may be short (an objective such as "ESCAPA"): matched only in that chapter.
                    if not unique or (len(seg.strip()) < short and not scopes[k]):
                        dropped += 1
                        continue
                    rows.add((h, k, scopes[k]))
    with open(os.path.join(SCENES, 'anchors.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('# generated by tools/scenes.py anchors: hashes of game texts (all languages) -> loc key\n')
        for h, k, sc in sorted(rows):
            f.write(('%016x %s %s' % (h, k, sc) if sc else '%016x %s' % (h, k)) + '\n')
    print('%d keys, %d anchors (%d ambiguous or short segments dropped)' % (len(keys), len(rows), dropped))
    objectives()


def objectives():
    """objectives.txt: hashes of every objective text (THOUGHTS_* keys, all languages) -> its key. The runtime learns
    which objective is on screen (description variants "KEY|THOUGHTS_…", and the scanner's objective target: the key
    names what it is about, e.g. THOUGHTS_0201K_TAKEBUS -> the "Bus" nearby). Hashes and key ids only."""
    rows, empty = set(), norm_hash('')
    for lang in LANGS:
        for k, v in loc(lang).items():
            if k.startswith('THOUGHTS_') and isinstance(v, str):
                for seg in segments(v):
                    h = norm_hash(seg)
                    if h != empty:
                        rows.add((h, k))
    with open(os.path.join(SCENES, 'objectives.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('# generated by tools/scenes.py anchors: hashes of objective texts (all languages) -> THOUGHTS key\n')
        for h, k in sorted(rows):
            f.write('%016x %s\n' % (h, k))
    print('%d objective anchors' % len(rows))


def script(scene):
    t = loc('ENG')
    for k, v in t.items():
        if k.startswith('X' + scene + '_'):
            print(k, '|', re.sub(r'\{[^}]*\}', ' ', v).strip())


def find(text, lang='ENG'):
    for k, v in loc(lang).items():
        if text.lower() in v.lower():
            print(k, '|', v[:150])


def check():
    keys = description_keys()
    for k in sorted(keys):
        if k.startswith('@') or k.startswith('#') or k.startswith('SEQ:') or k.startswith('VID:'):
            continue
        if k.endswith('*'):
            if not any(k2.startswith(k[:-1]) for k2 in loc('ENG')):
                print('PATTERN MATCHES NOTHING', k)
            continue
        missing = [l for l in LANGS if k not in loc(l)]
        if k not in loc('ENG'):
            print('UNKNOWN KEY', k)
        elif missing:
            print(k, 'missing in', ' '.join(missing))


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'anchors': anchors()
    elif cmd == 'script': script(sys.argv[2])
    elif cmd == 'find': find(sys.argv[2], *(sys.argv[3:4]))
    elif cmd == 'check': check()
    elif cmd == 'hash': print('%016x' % norm_hash(sys.argv[2]))
    else: print(__doc__)
