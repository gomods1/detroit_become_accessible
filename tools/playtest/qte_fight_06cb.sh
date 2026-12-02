#!/bin/sh
# Timed-actions measurement (2026-12-02): CONTINUAR (save = 06CB warehouse start, saves/session26_start) -> analyse
# the blue blood -> dev walk to the android lineup -> Enter on the look hint -> the Traci fight runs with its QTEs
# unanswered. Prints each QTE's window (spoken -> lost/won). Deploys the current build unless --nodeploy.
# Dev shortcut (the dev walk): measures the assist, not the player's route.
cd "$(dirname "$0")/../.."
D="/s/steam/steamapps/common/Detroit Become Human/dbh_access"
L="$D/DetroitAccess.log"
ND=""; [ "$1" = "--nodeploy" ] && ND="-NoDeploy"
waitfor() { timeout ${3:-60} sh -c "until tail -n +$2 \"$L\" | grep -q \"$1\"; do python tools/playtest/keys.py >/dev/null 2>&1; sleep 0.5; done"; }
taskkill //F //IM DetroitBecomeHuman.exe >/dev/null 2>&1; sleep 3
# The fight can reach a new checkpoint: start from the session-26 saves every time (cp -rp keeps the file times).
S="/c/Users/Nitropc/Saved Games/Quantic Dream/Detroit Become Human/S/76561198983806636/R/INTER_3"
rm -rf "$S/Default-cv1-sv7" "$S/Checkpoints-cv1-sv7" && cp -rp saves/session26_start/Default-cv1-sv7 saves/session26_start/Checkpoints-cv1-sv7 "$S/"
DBH_LAUNCH=direct pwsh -NoProfile -File tools/playtest/restart.ps1 -Wait 3 $ND > /dev/null
waitfor "focus: MenuMainContinueButton" 1 120 || { echo "no main menu"; exit 1; }
sleep 5
n=$(wc -l < "$L"); python tools/playtest/keys.py enter:150
waitfor "Tienes el control" $n 180 || { echo "no control"; exit 1; }
sleep 3
n=$(wc -l < "$L"); sh tools/playtest/select_item.sh "EStart Blue" >/dev/null; python tools/playtest/keys.py b
waitfor "prompt .*ANALIZAR" $n 40 || { echo "no analyse prompt"; exit 1; }
sleep 1; n=$(wc -l < "$L"); python tools/playtest/keys.py enter
waitfor "Tienes el control" $n 40; sleep 1
n=$(wc -l < "$L"); echo "walk -29.5 0.9 -28.9" > "$D/dev_cmd.txt"
waitfor "autowalk: stop" $n 60; sleep 3
n=$(wc -l < "$L"); python tools/playtest/keys.py enter
for i in $(seq 1 100); do python tools/playtest/keys.py >/dev/null 2>&1; sleep 1; done
tail -n +$n "$L" | python -c "
import re, sys
shown = {}
for line in sys.stdin:
    m = re.match(r'\[\s*([\d.]+)\] prompt (\w+): \'(.*?)\'', line)
    if m: shown[m.group(2)] = (float(m.group(1)), m.group(3)); continue
    m = re.match(r'\[\s*([\d.]+)\] i(lose|win) (\w+)', line)
    if m and m.group(3) in shown:
        t, what = shown.pop(m.group(3)); print(f'{what:32s} {float(m.group(1)) - t:5.2f} s  {m.group(2)}')
    m = re.match(r'\[\s*([\d.]+)\] (assists: .*)', line)
    if m: print('   ', m.group(1), m.group(2))
"
