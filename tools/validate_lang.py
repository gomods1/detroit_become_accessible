"""Checks the mod's translations against English (template rule 19: a release never ships with missing keys).

python -I tools/validate_lang.py [--missing LANG]

mod/lang/<CODE>.txt: every ENG key present, same {N} placeholders, no extra keys (except plural-category variants
<key>_one/_two/_few/_many/_zero of a key that takes a count); help_* keep the same number of '|' entry separators.
mod/scenes/<CODE>.txt: every ENG description key present (English is the runtime fallback, but a release needs them
all). [chapter] lines are only read from ENG.txt (by tools/scenes.py), translations may omit them.
--missing LANG prints the ENG lines whose keys LANG lacks (lang + scenes), ready to hand to a translator.
"""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mod")
CODES = ["ENG", "JPN", "POL", "RUS", "FRE", "ITA", "GER", "DUT", "DAN", "FIN", "NOR", "SWE", "SPA", "POR", "ARA",
         "GRE", "CZE", "HUN", "TUR", "CRO", "BRA", "MEX", "CHI", "KOR", "SCH"]
PH = re.compile(r"\{\d+\}")
PLURAL = re.compile(r"^(.*)_(zero|one|two|few|many)$")  # plural-category variants (core/text.cpp PluralCategory)


def read(path, scoped):
    """KEY -> text, or None when the file does not exist."""
    out = {}
    if not os.path.exists(path):
        return None
    with open(path, encoding="utf-8-sig") as f:
        for raw in f:
            line = raw.rstrip("\r\n")
            if not line.strip() or line.lstrip().startswith("#"):
                continue
            if scoped and line.startswith("[") and line.endswith("]"):
                continue  # chapter scopes matter only in ENG.txt (tools/scenes.py anchors)
            if "=" not in line:
                continue
            k, v = line.split("=", 1)
            out[k.strip()] = v
    return out


def check(kind, scoped):
    eng = read(os.path.join(ROOT, kind, "ENG.txt"), scoped)
    bad = 0
    for code in CODES[1:]:
        tr = read(os.path.join(ROOT, kind, code + ".txt"), scoped)
        if tr is None:
            print(f"{kind}/{code}: MISSING FILE")
            bad += 1
            continue
        missing = [k for k in eng if k not in tr]
        extra = [k for k in tr if k not in eng and not (PLURAL.match(k) and PLURAL.match(k).group(1) in eng)]
        ph = [k for k in eng if k in tr and sorted(PH.findall(eng[k])) != sorted(PH.findall(tr[k]))]
        ph += [k for k in tr if k not in eng and PLURAL.match(k) and PLURAL.match(k).group(1) in eng
               and sorted(PH.findall(eng[PLURAL.match(k).group(1)])) != sorted(PH.findall(tr[k]))]
        empty = [k for k in tr if not tr[k].strip()]
        # help_* texts are lists: entries separated by '|' (features/help.cpp); a translation keeps the count.
        ph += [k for k in eng if k.startswith("help_") and k in tr and eng[k].count("|") != tr[k].count("|")]
        if missing or extra or ph or empty:
            bad += 1
            print(f"{kind}/{code}: {len(missing)} missing, {len(extra)} extra, {len(ph)} placeholder mismatches, "
                  f"{len(empty)} empty")
            for k in (missing + extra + ph + empty)[:8]:
                print("   ", k)
    print(f"{kind}: {len(eng)} keys, {len(CODES) - 1 - bad} of {len(CODES) - 1} languages complete")
    return bad


def missing(code):
    for kind, scoped in (("lang", False), ("scenes", True)):
        eng = read(os.path.join(ROOT, kind, "ENG.txt"), scoped)
        tr = read(os.path.join(ROOT, kind, code + ".txt"), scoped) or {}
        rows = [k for k in eng if k not in tr]
        print(f"# {kind}/{code}.txt: {len(rows)} missing")
        for k in rows:
            print(f"{k}={eng[k]}")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--missing":
        missing(sys.argv[2])
    else:
        b = check("lang", False) + check("scenes", True)
        sys.exit(1 if b else 0)
