"""Map the cinematic clips the mod logged to capture frames, for describing (CLAUDE.md "Describe as you go").
The mod log has game-relative times ("[  123.456] scenes: sequence 0101_sX/clip"); capture.py's index.tsv has wall
times (HHMMSS) per frame. Subtitle lines appear in both: their median offset aligns the two clocks.

  python -I tools/seqmap.py <mod log> <chapter capture dir> [sequence prefix]
Writes <capture dir>/seqmap.tsv: sequence/clip, wall time, the 3 frames from the clip's start on, and the
subtitles spoken in the 10 s after it. Ambient clips (cyc, idle, loops) are left out as in tools/coverage.py."""
import os, re, statistics, sys

AMBIENT = re.compile(r'cyc|cycle|homeless|crowd|npc|pby|idle|sound|aiba|loop|ambient|random|listener|init', re.I)


def wall(hms):
    hms = hms.zfill(6)
    return int(hms[:2]) * 3600 + int(hms[2:4]) * 60 + int(hms[4:6])


def main():
    log, cap = sys.argv[1], sys.argv[2]
    prefix = sys.argv[3] if len(sys.argv) > 3 else ''
    subs_log, seqs = [], []
    for line in open(log, encoding='utf-8', errors='replace'):
        m = re.match(r'\[\s*([\d.]+)\] (.*)', line)
        if not m:
            continue
        t, rest = float(m.group(1)), m.group(2)
        if rest.startswith('subtitle: '):
            subs_log.append((t, rest[10:].strip()))
        elif rest.startswith('scenes: sequence ') and not rest.startswith('scenes: sequence SEQ:'):
            name = rest[17:].strip()
            if name.startswith(prefix) and not AMBIENT.search(name):
                seqs.append((t, name))
    frames, subs_cap = [], []
    for line in open(os.path.join(cap, 'index.tsv'), encoding='utf-8', errors='replace'):
        r = line.rstrip('\n').split('\t')
        if len(r) < 5 or not r[0].isdigit():
            continue
        w = wall(r[0])
        frames.append((w, r[1]))
        if r[3] == 'sub':
            subs_cap.append((w, r[4].strip()))
    offsets = []
    for t, text in subs_log:
        for w, ct in subs_cap:
            if ct == text:
                offsets.append(w - t)
    # A chapter replayed twice has two runs in the capture: keep the offsets of the run this log belongs to.
    if not offsets:
        sys.exit('no subtitle in common between the log and the capture')
    med = statistics.median(offsets)
    near = [o for o in offsets if abs(o - med) < 5]
    off = statistics.median(near)
    out = ['# sequence/clip\twall\tframes\tsubtitles in the next 10 s']
    seen = set()
    for t, name in seqs:
        if name in seen:
            continue
        seen.add(name)
        w = t + off
        fr = [f for fw, f in frames if fw >= w - 1][:3]
        said = ' | '.join(s for st, s in subs_log if t <= st <= t + 10)
        out.append(f'{name}\t{int(w) // 3600:02d}{int(w) % 3600 // 60:02d}{int(w) % 60:02d}\t{" ".join(fr)}\t{said}')
    p = os.path.join(cap, 'seqmap.tsv')
    open(p, 'w', encoding='utf-8').write('\n'.join(out) + '\n')
    print(f'{len(seen)} clips, clock offset {off:.1f} s ({len(near)} subtitle matches) -> {p}')


if __name__ == '__main__':
    main()
