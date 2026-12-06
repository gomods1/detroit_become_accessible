"""Coverage of the story with the mod: which chapters and cinematic sequences have been played (seen by the mod) and
which have audio descriptions. Writes COVERAGE.md.

  python -I tools/coverage.py

Sources:
- every chapter: GUI_MENU_CHAPTERS_<code> in extract/loc/ENG.json;
- every story sequence: re/story_sequences.txt (engine scripts, names <engine chapter>_<sequence>);
- played: tools/played.txt (hand-kept), shots/capture/<chapter>/index.tsv (capture.py), and the mod logs in the
  game's dbh_access folder ("scenes: sequence <seq>/<clip>", "scenes: chapter <code> loaded");
- described: mod/scenes/ENG.txt keys (SEQ: or USE:<seq>[/<clip>], @<chapter>, X<engine code>_..., THOUGHTS_<engine code>...).
Engine chapter codes (0501K) are mapped to GUI chapters (05K) from the captures, where both are logged.
Ambient sequences (crowd extras, idle loops, sounds) are counted apart: they need no description.
"""
import collections, glob, json, os, re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOGS = r'S:\steam\steamapps\common\Detroit Become Human\dbh_access'
AMBIENT = re.compile(r'cyc|cycle|homeless|crowd|npc|pby|idle|sound|aiba|loop|ambient|random|listener|init', re.I)
SKIP_CH = {'OLD', 'RUNNING'}
SKIP_SEQ = re.compile(r'^9999X_')  # main menu (Chloe): described by X5002X_MAINMENU_*


def engine_code(name):
    # The hostage chapter's scripts carry no chapter letter (DETROIT_0101_HOSTAGE_*: logged '0101_s...').
    m = re.match(r'(?:SEQ:|USE:|X|THOUGHTS_)?(\d{4}[A-Z]?)(?=_)', name)
    return m.group(1) if m else None


def main():
    loc = json.load(open(os.path.join(ROOT, 'extract', 'loc', 'ENG.json'), encoding='utf-8'))
    chapters = {k[18:]: v for k, v in loc.items() if k.startswith('GUI_MENU_CHAPTERS_') and k[18:] not in SKIP_CH}

    played = {}
    for line in open(os.path.join(ROOT, 'tools', 'played.txt'), encoding='utf-8'):
        p = line.split(None, 2)
        if len(p) >= 2 and not line.startswith('#'):
            played[p[0]] = (p[1], p[2].strip() if len(p) > 2 else '')

    # Sequences the mod has seen, and engine code -> GUI chapter votes (captures log both).
    seen = collections.defaultdict(set)  # sequence -> clips
    votes = collections.defaultdict(collections.Counter)
    frames = collections.Counter()
    for idx in glob.glob(os.path.join(ROOT, 'shots', 'capture', '*', 'index.tsv')):
        for line in open(idx, encoding='utf-8', errors='replace'):
            r = line.rstrip('\n').split('\t')
            if len(r) < 5:
                continue
            frames[r[2]] += 1
            if r[3] in ('seq', 'seq+') and not r[4].startswith('SEQ:'):
                seq, _, clip = r[4].strip().partition('/')
                seen[seq].add(clip)
                ec = engine_code(seq)
                if ec and r[2] in chapters and not SKIP_SEQ.match(seq):
                    votes[ec][r[2]] += 1
    logged_ch = set()
    for log in glob.glob(os.path.join(LOGS, '*.log')):
        for line in open(log, encoding='utf-8', errors='replace'):
            m = re.search(r'scenes: sequence (?!SEQ:)(.+)', line)
            if m:
                seq, _, clip = m.group(1).strip().partition('/')
                seen[seq].add(clip)
            m = re.search(r'scenes: chapter (\w+) (?:loaded|started|resumed)', line)
            if m:
                logged_ch.add(m.group(1))
    # Descriptions, attributed to the chapter of their ENG.txt section ("# 05K ...", "[05K]", "@05K=").
    desc, desc_per_ch, cur = set(), collections.Counter(), ''
    for line in open(os.path.join(ROOT, 'mod', 'scenes', 'ENG.txt'), encoding='utf-8-sig'):
        line = line.strip()
        m = re.match(r'#\s*(\w+)\s', line + ' ')
        if m and m.group(1) in chapters:
            cur = m.group(1)
        if line.startswith('[') and line.endswith(']') and line[1:-1] in chapters:
            cur = line[1:-1]
        if not line or line.startswith('#') or line.startswith('[') or '=' not in line:
            continue
        keys = line.split('=', 1)[0].split('|')
        desc.update(keys)
        k = keys[0]
        ch = k[1:].split(':')[0] if k.startswith('@') else cur
        if k.startswith('X5002X'):
            continue  # main menu
        if ch in chapters:
            desc_per_ch[ch] += 1
            ec = engine_code(k)
            if ec and not k.startswith('@'):
                votes[ec][ch] += 1
    ec2ch = {ec: c.most_common(1)[0][0] for ec, c in votes.items()}
    desc_seq = {k[4:].split('/')[0] for k in desc if k.startswith(('SEQ:', 'USE:'))}
    # Sequences reviewed against the captures and found to need no description (tools/coverage_reviewed.txt:
    # "<sequence or prefix*> <reason>"): NPC actions under the play camera, door prompts, loops, duplicates.
    reviewed = []
    rp = os.path.join(ROOT, 'tools', 'coverage_reviewed.txt')
    if os.path.exists(rp):
        for line in open(rp, encoding='utf-8'):
            if line.strip() and not line.startswith('#'):
                reviewed.append(line.split()[0])
    def is_reviewed(seq):
        return any(seq.startswith(r[:-1]) if r.endswith('*') else seq == r for r in reviewed)

    # Story sequences per engine code.
    story = collections.defaultdict(list)
    for line in open(os.path.join(ROOT, 're', 'story_sequences.txt'), encoding='utf-8'):
        s = line.strip()
        if s and not s.startswith('#') and not SKIP_SEQ.match(s):
            story[s.split('_')[0]].append(s)

    out = ['# Coverage: what has been played with the mod and what is described',
           '',
           'Generated by `python -I tools/coverage.py` (do not edit by hand; hand data: `tools/played.txt`). Story',
           'sequences: engine cinematic scripts (re/story_sequences.txt), ambient ones (extras, idle loops, sounds)',
           'excluded. "Seen" = the mod logged the sequence (captures or logs); a sequence seen but not described needs',
           'a description; a sequence never seen needs a playthrough (another branch, a missed path, a failure).',
           'Chapters played before sequence logging (session 9) show "-": replay them with capture.py running.',
           '',
           '## Chapters',
           '',
           '| Chapter | Title | Played | Capture frames | Descriptions | Engine scripts | Story seqs seen / total | Seen, not described |',
           '|---|---|---|---:|---:|---|---:|---:|']
    ch_ecs = collections.defaultdict(list)
    for ec, ch in ec2ch.items():
        ch_ecs[ch].append(ec)
    todo_lines, unseen_lines = [], []
    for ch in sorted(chapters):
        st, note = played.get(ch, ('', ''))
        if not st:
            st = 'seen in log' if ch in logged_ch or frames[ch] else 'no'
        ecs = sorted(ch_ecs.get(ch, []))
        tot = sn = nd = 0
        for ec in ecs:
            for s in story.get(ec, []):
                if AMBIENT.search(s.split('_', 1)[1] if '_' in s else s):
                    continue
                tot += 1
                if s in seen:
                    sn += 1
                    if s not in desc_seq and not is_reviewed(s):
                        nd += 1
                        todo_lines.append(f'- {ch} `{s}` (clips: {", ".join(sorted(seen[s]))[:160]})')
                else:
                    unseen_lines.append((ch, s))
        out.append(f'| {ch} | {' '.join(w[:1].upper() + w[1:].lower() for w in chapters[ch].split())} | {st} | {frames[ch]} | {desc_per_ch[ch]} | '
                   f'{" ".join(ecs) or "-"} | {f"{sn} / {tot}" if ecs else "-"} | {nd if ecs else "-"} |')
    out += ['', 'Notes from tools/played.txt:', '']
    out += [f'- {c}: {played[c][0]}, {played[c][1]}' for c in sorted(played)]
    unmapped = sorted(ec for ec in story if ec not in ec2ch)
    out += ['', '## Engine scripts not seen with the mod yet', '',
            'No sequence of these engine chapter codes was ever logged, so their GUI chapter is not known here:',
            ' '.join(f'{ec} ({sum(1 for s in story[ec] if not AMBIENT.search(s))})' for ec in unmapped), '',
            '## Seen, not described (write descriptions from shots/capture)', '']
    out += todo_lines or ['(none)']
    out += ['', '## Not seen in played chapters (other branches, missed paths: replay to describe)', '']
    for ch in sorted({c for c, _ in unseen_lines}):
        names = [s.split('_', 1)[1] for c, s in unseen_lines if c == ch]
        out.append(f'- **{ch}** ({len(names)}): ' + ', '.join(names))
    open(os.path.join(ROOT, 'COVERAGE.md'), 'w', encoding='utf-8', newline='\n').write('\n'.join(out) + '\n')
    print('\n'.join(out[:11 + len(chapters)]))


if __name__ == '__main__':
    main()
