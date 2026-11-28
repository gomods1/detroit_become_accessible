"""Static check for the mod: a gfx::Value variable used as the output of GetMember / Invoke / FindByClass more than
once in the same function without a Release() in between. Scaleform links an output value into its movie's
external-value list (pNext/pPrev); writing into a value that is still linked links it twice and corrupts that list,
which the movie walks when it is destroyed. Heuristic, prints candidates to review by hand.
Usage: python -I tools/re/reuse_scan.py mod/src"""
import os, re, sys

OUT = re.compile(r'\b(?:gfx::)?(GetMember|Invoke|FindByClass)\s*\(([^;]*?)&\s*([A-Za-z_][\w\.\->\[\]]*)\s*[,)]')
REL = re.compile(r'\b([A-Za-z_][\w\.\->\[\]]*)\s*(?:\.|->)\s*(Release|Forget)\s*\(')
FUNC = re.compile(r'^[A-Za-z].*\)\s*(const\s*)?\{\s*$')

for root, _, files in os.walk(sys.argv[1]):
    for f in files:
        if not f.endswith('.cpp'):
            continue
        path = os.path.join(root, f)
        lines = open(path, encoding='utf-8', errors='replace').read().split('\n')
        outs = {}  # var -> line of last output use
        for i, line in enumerate(lines, 1):
            if FUNC.match(line):
                outs = {}
            for m in REL.finditer(line):
                outs.pop(m.group(1), None)
            if 'gfx::Value ' in line or re.search(r'^\s*Value\s', line):  # a declaration resets the variable
                for name in re.findall(r'Value\s+([A-Za-z_]\w*)', line):
                    outs.pop(name, None)
            for m in OUT.finditer(line):
                var = m.group(3)
                if var in outs:
                    print(f'{path}:{i}: {var} reused as {m.group(1)} output (previous at line {outs[var]})')
                outs[var] = i
