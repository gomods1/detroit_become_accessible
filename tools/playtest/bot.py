"""Player stand-in with rules (dev only): every new mod log line matching a rule's regex sends that rule's keys
(keys.py syntax, space-separated). Runs until a line matches --until, or --timeout seconds pass. Keeps the game in
front while waiting (the game only advances then). Prints spoken / HUD / choice lines as they come.
Usage: python tools/playtest/bot.py --until "MISIÓN FALLIDA|BLUEBLOOD" "Para el objetivo: EWitness=>enter" "1: PREGUNTAR A HANK=>1"
A rule fires at most once per ${--gap} seconds (default 3) so a line repeated by the mod does not double the keys."""
import argparse, os, re, subprocess, sys, time

LOG = r"S:\steam\steamapps\common\Detroit Become Human\dbh_access\DetroitAccess.log"
KEYS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "keys.py")
SHOW = re.compile(r"Spoke|hud:|choices: .* read|QDF_dataFound|QDF_missingData|scenes: sequence 0601C_s(Alias|Disconn)")


def main():
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    ap = argparse.ArgumentParser()
    ap.add_argument("--until", default="MISIÓN FALLIDA")
    ap.add_argument("--timeout", type=float, default=600)
    ap.add_argument("--gap", type=float, default=3)
    ap.add_argument("rules", nargs="+")
    a = ap.parse_args()
    rules = []
    for r in a.rules:
        pat, keys = r.split("=>", 1)
        rules.append([re.compile(pat), keys.split(), 0.0])
    until = re.compile(a.until)
    f = open(LOG, "rb")
    f.seek(0, 2)
    end = time.time() + a.timeout
    last_front = 0.0
    buf = b""
    while time.time() < end:
        chunk = f.read()
        if not chunk:
            if time.time() - last_front > 1.0:
                subprocess.run([sys.executable, KEYS], capture_output=True)
                last_front = time.time()
            time.sleep(0.3)
            continue
        buf += chunk
        *lines, buf = buf.split(b"\n")
        for raw in lines:
            line = raw.decode("utf-8", "replace").rstrip("\r")
            if SHOW.search(line) and "subtitle" not in line:
                print(line[:220], flush=True)
            if until.search(line):
                print("UNTIL:", line[:200], flush=True)
                return 0
            for rule in rules:
                if rule[0].search(line) and time.time() - rule[2] > a.gap:
                    rule[2] = time.time()
                    print(">>>", " ".join(rule[1]), flush=True)
                    subprocess.run([sys.executable, KEYS] + rule[1], capture_output=True)
                    rule[2] = time.time()  # the gap counts from the end of the keys (a wait inside them included)
                    break
    print("TIMEOUT")
    return 1


if __name__ == "__main__":
    sys.exit(main())
