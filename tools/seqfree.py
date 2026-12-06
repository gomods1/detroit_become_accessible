"""Which SEQ: descriptions fired while the player was free (no cinematic camera holding the player within 3 s)?
Interactive sequences start their clip when the player comes near: a close-up description anchored there speaks
early (02C magazines, 2026-12-06): such keys should be USE:. Usage: python -I tools/seqfree.py [logs...]"""
import glob, re, sys
from collections import defaultdict

files = sys.argv[1:] or glob.glob('dumps/logs/*.log')
held_after = defaultdict(int); free = defaultdict(int); where = {}
for f in files:
    rows = []
    for line in open(f, encoding='utf-8', errors='replace'):
        m = re.match(r'\[\s*([\d.]+)\] (.*)', line)
        if m: rows.append((float(m.group(1)), m.group(2)))
    state = (0, 1)
    states = []  # (t, layers, input)
    for t, s in rows:
        m = re.match(r'control: camera layers (-?\d+), player input (-?\d+)', s)
        if m: states.append((t, int(m.group(1)), int(m.group(2))))
    def held_at(t0, t1):
        cur = (0, 1)
        for t, l, i in states:
            if t <= t0: cur = (l, i)
        if cur[0] > 0 and cur[1] != 1: return True
        return any(t0 < t <= t1 and l > 0 and i != 1 for t, l, i in states)
    for t, s in rows:
        m = re.match(r'scenes: sequence (SEQ:\S+)', s)
        if not m: continue
        k = m.group(1)
        if held_at(t, t + 3): held_after[k] += 1
        else:
            free[k] += 1; where.setdefault(k, f'{f}@{t}')
for k in sorted(set(free) | set(held_after)):
    if free[k]:
        print(f'{k}: free {free[k]} held {held_after[k]}  e.g. {where[k]}')
