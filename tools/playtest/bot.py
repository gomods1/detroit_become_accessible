r"""Player stand-in with rules (dev only): every new mod log line matching a rule's regex sends that rule's keys
(keys.py syntax, space-separated). Runs until a line matches --until, or --timeout seconds pass. Keeps the game in
front while waiting (the game only advances then). Prints spoken / HUD / choice lines as they come.
Usage: python tools/playtest/bot.py --until "MISIÓN FALLIDA|BLUEBLOOD" "Para el objetivo: EWitness=>enter" "1: PREGUNTAR A HANK=>1"
A rule fires at most once per ${--gap} seconds (default 3) so a line repeated by the mod does not double the keys.
Tokens "arm" / "devnext" (dev only, never a player key) sends the next command of --devseq "cmd1|cmd2|..." to the mod's dev
channel (dbh_access\dev_cmd.txt), e.g. "select EWitness 02": tests pick the next witness the way a player would after
deciding where to go."""
import argparse, os, re, subprocess, sys, time

LOG = r"S:\steam\steamapps\common\Detroit Become Human\dbh_access\DetroitAccess.log"
DEVCMD = os.path.join(os.path.dirname(LOG), "dev_cmd.txt")
KEYS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "keys.py")
SHOW = re.compile(r"Spoke|hud:|choices: .* read|QDF_dataFound|QDF_missingData|scenes: sequence 0601C_s(Alias|Disconn)")


ARMED = [False]
# A dev command waiting to succeed: [command, keys to send after it, next try time, sent at (0 = not in flight)].
PENDING = []


def send_dev(cmd):
    print("dev:", cmd, flush=True)
    with open(DEVCMD, "w", encoding="utf-8") as f:
        f.write(cmd)


def run(tokens, devseq):
    """Keys in order. "arm" arms the next "devnext". "devnext", when armed, takes the next --devseq command and sends
    it; the rule's remaining keys wait until the mod's scanner finds the thing (retried every 3 s while it says
    "nothing matches": 06CB enables the next witnesses only after Hank's line). Not armed: the rest is dropped."""
    part = []
    for i, t in enumerate(tokens):
        if t == "arm":
            ARMED[0] = True
        elif t == "devnext":
            if part:
                subprocess.run([sys.executable, KEYS] + part, capture_output=True)
            if not ARMED[0] or not devseq:
                return
            ARMED[0] = False
            cmd = devseq.pop(0)
            send_dev(cmd)
            PENDING[:] = [cmd, tokens[i + 1:], 0.0, time.time()]
            return
        else:
            part.append(t)
    if part:
        subprocess.run([sys.executable, KEYS] + part, capture_output=True)


def pending_line(line):
    """A log line while a dev command is in flight: "nothing matches" schedules a retry."""
    if PENDING and PENDING[3] and "nothing matches" in line:
        PENDING[2] = time.time() + 3.0
        PENDING[3] = 0.0


def pending_tick():
    if not PENDING:
        return
    cmd, rest, retry_at, sent = PENDING
    if sent and time.time() - sent > 1.5:  # no "nothing matches" since it was sent: found
        PENDING[:] = []
        print(">>> (after dev)", " ".join(rest), flush=True)
        if rest:
            subprocess.run([sys.executable, KEYS] + rest, capture_output=True)
    elif not sent and time.time() >= retry_at:
        send_dev(cmd)
        PENDING[3] = time.time()


def main():
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    ap = argparse.ArgumentParser()
    ap.add_argument("--until", default="MISIÓN FALLIDA")
    ap.add_argument("--timeout", type=float, default=600)
    ap.add_argument("--gap", type=float, default=3)
    ap.add_argument("--devseq", default="")
    ap.add_argument("rules", nargs="+")
    a = ap.parse_args()
    rules = []
    for r in a.rules:
        pat, keys = r.split("=>", 1)
        rules.append([re.compile(pat), keys.split(), 0.0])
    until = re.compile(a.until)
    devseq = [c for c in a.devseq.split("|") if c]
    f = open(LOG, "rb")
    f.seek(0, 2)
    end = time.time() + a.timeout
    last_front = 0.0
    buf = b""
    while time.time() < end:
        pending_tick()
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
            pending_line(line)
            if SHOW.search(line) and "subtitle" not in line:
                print(line[:220], flush=True)
            if until.search(line):
                print("UNTIL:", line[:200], flush=True)
                return 0
            for rule in rules:
                if rule[0].search(line) and time.time() - rule[2] > a.gap:
                    rule[2] = time.time()
                    print(">>>", " ".join(rule[1]), flush=True)
                    run(rule[1], devseq)
                    rule[2] = time.time()  # the gap counts from the end of the keys (a wait inside them included)
                    break
    print("TIMEOUT")
    return 1


if __name__ == "__main__":
    sys.exit(main())
