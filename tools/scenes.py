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



def _code(key):
    m = re.match(r'(?:X|THOUGHTS_)(\d{4}[A-Z])', key)
    return m.group(1) if m else ''


def _scene_line(key):
    """X0301K_BUS_INTRO_PC_X03KKARA_WAKEUP -> ('X0301K_BUS_INTRO', 'X03KKARA_WAKEUP'): the scene and the line id."""
    m = re.match(r'(X\d{4}[A-Z]_[^_]+_[^_]+)_(?:PC|FA|VO)_(.+)$', key)
    return (m.group(1), m.group(2)) if m else (key, key)


def harmless_owner(k, member, o, scope):
    """May loc key o share a text segment with description key k (through its member loc key)?
    - the same key, or a key of k's own "PREFIX*" pattern;
    - a variant of the same line in the same scene (PC / FA takes, "WAKEUP" / "WAKEUPSEC");
    - in a chapter scope, a key of another engine chapter (never shown while this chapter is loaded); objectives
      (THOUGHTS_) in a scope also share with anything (their own text, e.g. Todd's "DON'T MOVE" order).
    Other keys of the same chapter would fire the description at another moment (02K: "It's all your fault!" of the
    dinner fired Alice's death description)."""
    if o == member or o == k or (k.endswith('*') and o.startswith(k[:-1])):
        return True
    (sk, lk), (so, lo) = _scene_line(member), _scene_line(o)
    if sk == so and (lo.startswith(lk) or lk.startswith(lo)):
        return True
    if scope:
        if k.startswith('THOUGHTS_'):
            return True
        return _code(o) != _code(member)
    return False

def anchors():
    scopes = description_scopes()
    keys = sorted(k for k in scopes if not k.startswith('@') and not k.startswith('#') and not k.startswith('SEQ:') and not k.startswith('USE:') and not k.startswith('VID:') and not k.startswith('AREA:'))
    rows, empty = set(), norm_hash('')
    dropped = 0
    # Owners of every text segment over ALL languages: the runtime matches hashes whatever the game language, so a
    # Czech "No?!" collides with a Spanish "¡No!" (02K: Kara's "¡No!" fired the dinner description, 2026-11-29).
    owners = {}
    for lang in LANGS:
        for k2, v in loc(lang).items():
            if isinstance(v, str):
                for seg in segments(v):
                    owners.setdefault(norm_hash(seg), set()).add(k2)
    for lang in LANGS:
        t = loc(lang)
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
                    others = [o for o in owners.get(h, ()) if not harmless_owner(k, m, o, scopes[k])]
                    is_short = len(seg.strip()) < short
                    # Objectives (THOUGHTS_) are short whole texts ("ESCAPA"): allowed short in a chapter scope.
                    short_ok = k.startswith('THOUGHTS_') and bool(scopes[k])
                    if others or (is_short and not short_ok):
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
        if k.startswith('@') or k.startswith('#') or k.startswith('SEQ:') or k.startswith('USE:') or k.startswith('VID:') or k.startswith('AREA:'):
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
