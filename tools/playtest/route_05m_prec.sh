#!/bin/sh
# 05M "Jericho" from the CONTINUAR checkpoint at the parking entrance (state continueTrail) to the door of the office
# building, with player keys only (PageUp/PageDown, Tab, B, Enter, Backspace; the script reads the spoken log the way
# a player listens):
#   Qr Code 05 from the ground (2 symbols), dumpster (MOVER, SUBIR), last symbol from the roof, first preconstruction
#   (roof gap), drop into the yard, Qr Code 08 (3 symbols), second preconstruction (to the door).
# Each preconstruction section: Tab (route 1) + Enter (preview); a route that fails: Backspace (rewind), Tab, Enter.
# Usage: route_05m_prec.sh [--relaunch [--nodeploy]] [--stop-after qr5|prec1|qr8] [--from 1..7] (step numbers below)
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
K="python tools/playtest/keys.py"
STOP=""; FROM=1
if [ "$1" = "--relaunch" ]; then shift; if [ "$1" = "--nodeploy" ]; then shift; sh tools/playtest/to_game.sh --nodeploy | tail -1; else sh tools/playtest/to_game.sh | tail -1; fi; fi
while [ -n "$1" ]; do case "$1" in --stop-after) STOP="$2"; shift 2;; --from) FROM="$2"; shift 2;; *) shift;; esac; done
step() { [ "$FROM" -le "$1" ]; }
wait_for() { timeout "$2" sh -c "until tail -n +$3 \"$L\" | grep -q \"$1\"; do sleep 1; done"; }
mark() { echo $(( $(wc -l < "$L") + 1 )); }
category() {  # PageDown until the scanner says the category $1
  for i in 1 2 3 4 5; do m=$(mark); $K pgdn; sleep 1.6; tail -n +$m "$L" | grep -q "Spoke: $1" && return 0; done; return 1
}
choose() {  # Tab until the spoken item contains $1
  for i in $(seq 1 14); do tail -n 3 "$L" | grep "Spoke: " | tail -1 | grep -q "$1" && return 0; $K tab; sleep 1.5; done; return 1
}
view_aim() {  # Enter until no symbol is pending (each Enter aims at one)
  for i in 1 2 3; do
    m=$(mark); $K enter:120
    wait_for 'left click\|unreachable\|No quedan\|sweep ended\|PISTA ACTUALIZADA' 70 $m || return 1
    sleep 3
    tail -n +$m "$L" | grep -q 'PISTA ACTUALIZADA\|No quedan\|símbolo oculto' && return 0
  done
}
precon() {  # play a preconstruction view until CALCULAR, then CALCULAR and EJECUTAR
  m=$(mark)
  wait_for 'Spoke (event): Preconstrucción' 20 $m || { echo "no preconstruction view"; return 1; }
  fails=0  # routes of the current section that failed: Tab one further each time
  for step in $(seq 1 12); do
    sleep 2
    for t in $(seq 0 $fails); do
      m=$(mark); $K tab
      wait_for 'Apuntada\|No se pudo apuntar' 25 $m || { echo "aim failed"; return 1; }
      sleep 1
    done
    m=$(mark); $K enter:120
    wait_for 'preview ended' 30 $m || { echo "no preview end"; return 1; }
    sleep 2
    if tail -n +$m "$L" | grep -q 'Esta ruta falla'; then
      fails=$((fails + 1))
      m=$(mark); $K bksp; wait_for 'rewind ended' 30 $m || { echo "no rewind end"; return 1; }
      continue
    fi
    fails=0
    tail -n +$m "$L" | grep -q 'Spoke (event): CALCULAR' && break
  done
  m=$(mark); $K enter:120
  wait_for 'Spoke (event): EJECUTAR' 25 $m || { echo "no EJECUTAR"; return 1; }
  sleep 1; $K enter:120; sleep 12
}
S=$(mark)
if step 1; then
# 1. Qr Code 05 from the ground.
category Lugares || { echo "no Places"; exit 1; }
choose "Qr Code 05," || { echo "no Qr Code 05"; exit 1; }
m=$(mark); $K b
wait_for 'Spoke (event): EXAMINAR' 60 $m || { echo "no EXAMINAR at Qr Code 05"; exit 1; }
sleep 1; m=$(mark); $K enter:120
wait_for 'Vista de búsqueda' 30 $m || { echo "no view"; exit 1; }
sleep 2; view_aim; sleep 2; $K bksp
fi
if step 2; then
# 2. The dumpster (the objective helper chooses it) and the climb.
m=$(mark)
wait_for 'Para el objetivo: Parking Push Dumpster' 20 $S || { echo "no dumpster hint"; exit 1; }
$K b
wait_for 'Spoke (event): MOVER' 40 $m || { echo "no MOVER"; exit 1; }
sleep 1; $K enter:120
wait_for 'Spoke (event): SUBIR' 40 $m || { echo "no SUBIR"; exit 1; }
sleep 1; m=$(mark); $K enter:120
fi
if step 3; then
# 3. The last symbol from the roof: one Enter must open the view (the clue hint must not take it).
wait_for 'Spoke (event): EXAMINAR' 40 $m || { echo "no EXAMINAR on the roof"; exit 1; }
sleep 3; m=$(mark); $K enter:120
wait_for 'Vista de búsqueda' 20 $m || { echo "roof EXAMINAR: one Enter did not open the view"; exit 1; }
sleep 2; view_aim
[ "$STOP" = "qr5" ] && exit 0
fi
if step 4; then
# 4. First preconstruction: Enter right after PRECONSTRUIR is drawn (the helper's Qr Code 08 choice is older).
m=$(mark)
wait_for 'Spoke (event): PRECONSTRUIR' 40 $m || { echo "no PRECONSTRUIR"; exit 1; }
sleep 4; $K enter:120
precon || exit 1
[ "$STOP" = "prec1" ] && exit 0
fi
if step 5; then
# 5. Down into the yard: walk toward Qr Code 08 (no path: the steer stops at the drop).
category Lugares; choose "Qr Code 08," || { echo "no Qr Code 08"; exit 1; }
m=$(mark); $K b
wait_for 'un paso en el camino\|Spoke (event): DEJARSE' 60 $m || { echo "no drop on the way"; exit 1; }
sleep 1; m=$(mark); $K enter:120; sleep 6
fi
if step 6; then
# 6. Qr Code 08: B again (still chosen), EXAMINAR on the way, three symbols.
m=$(mark); $K b
wait_for 'Spoke (event): EXAMINAR' 60 $m || { echo "no EXAMINAR at Qr Code 08"; exit 1; }
sleep 1; m=$(mark); $K enter:120
wait_for 'Vista de búsqueda' 30 $m || { echo "no Qr Code 08 view"; exit 1; }
sleep 2; view_aim
[ "$STOP" = "qr8" ] && exit 0
fi
if step 7; then
# 7. Second preconstruction (to the door).
m=$(mark)
wait_for 'Spoke (event): PRECONSTRUIR' 40 $m || { echo "no second PRECONSTRUIR"; exit 1; }
sleep 4; $K enter:120
precon || exit 1
fi
tail -n +$S "$L" | grep -E "Spoke|walk: |perform: stopping" | grep -v CARL_ | cut -c1-200 | tail -60
echo "done"
