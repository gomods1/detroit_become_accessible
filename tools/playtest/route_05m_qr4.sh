#!/bin/sh
# 05M "Jericho": route_05m_qr3.sh, then Qr Code 04 behind the street fence with player keys only:
# B to the helper's "Qr Code 04" + Enter (EXAMINAR) + Enter per symbol (2 of 3); Enter (the hidden-symbol sweep:
# "SÍMBOLO OCULTO"); Enter (the announced AGACHARSE) + Enter (hold Q);
# "Street Palette" + Enter (MOVER); "Qr Code 04" + Enter + Enter (third symbol).
# Usage: route_05m_qr4.sh [--relaunch [--nodeploy]]
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
wait_for() { timeout "$2" sh -c "until tail -n +$3 \"$L\" | grep -q \"$1\"; do sleep 1; done"; }
view() {  # Enter until a search view opens (the prompt may come late)
  for t in 1 2 3; do
    python tools/playtest/keys.py enter:120
    wait_for 'Vista de búsqueda' 20 "$1" && return 0
  done
  return 1
}
aim() {  # Enter: aim at the next symbol
  n=$(wc -l < "$L"); sleep 1
  python tools/playtest/keys.py enter:120
  wait_for 'left click\|not centred\|performing\|unreachable\|No quedan\|sweep ended' 60 $n
  sleep 3
}
sh tools/playtest/route_05m_qr3.sh "$@" | tail -1
wait_for 'Para el objetivo: Qr Code 04' 25 1 || { echo "no Qr Code 04 hint"; exit 1; }
sleep 1
m=$(wc -l < "$L")
python tools/playtest/keys.py b
wait_for 'autowalk: stop\|steer ended' 90 $m
sleep 2
view $m || { echo "no Qr04 view"; exit 1; }
aim; aim
# The view stays: only a hidden symbol is left ("símbolo oculto ... Intro mira alrededor").
wait_for 'símbolo oculto' 15 $m || echo "(no hidden-symbol cue)"
aim
m3=$(wc -l < "$L")
# "AGACHARSE (Climb Fence Street)" is drawn once the view closes: Enter performs the announced prompt.
wait_for 'AGACHARSE' 20 $m || { echo "no AGACHARSE"; exit 1; }
sleep 1
python tools/playtest/keys.py enter:120
wait_for 'mantén Q' 15 $m3 && { sleep 1; python tools/playtest/keys.py enter:120; }
sleep 10
sh tools/playtest/go.sh "Street Palette" 8 > /dev/null
m4=$(wc -l < "$L")
sh tools/playtest/go.sh "Qr Code 04" 3 > /dev/null
view $m4 && aim
sleep 6
tail -n +$m "$L" | grep -E "Spoke|selection: ('|hidden)|walk: '|scenes: sequence 0501M" | grep -v CARL_ | cut -c1-200
