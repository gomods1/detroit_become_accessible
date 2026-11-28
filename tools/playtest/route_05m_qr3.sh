#!/bin/sh
# 05M "Jericho": route_05m_qr2.sh (Qr Code 02), then the objective helper's "Qr Code 03" (B walks to its script zone
# in front of the wall), EXAMINAR (Enter) and Enter for each symbol. Usage: route_05m_qr3.sh [--relaunch [--nodeploy]]
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
sh tools/playtest/route_05m_qr2.sh "$@" | tail -1
timeout 20 sh -c "until grep -q 'Para el objetivo: Qr Code 03' \"$L\"; do sleep 1; done" || { echo "no Qr Code 03 hint"; exit 1; }
sleep 1
m=$(wc -l < "$L")
python tools/playtest/keys.py b
timeout 120 sh -c "until tail -n +$m \"$L\" | grep -q 'autowalk: stop\|steer ended'; do sleep 2; done"
sleep 3
python tools/playtest/keys.py enter:120
# The prompt may come late (the search walks round); Enter again if no view came.
for t in 1 2 3; do
  timeout 25 sh -c "until tail -n +$m \"$L\" | grep -q 'Vista de búsqueda'; do sleep 1; done" && break
  python tools/playtest/keys.py enter:120
done
tail -n +$m "$L" | grep -q 'Vista de búsqueda' || { echo "no search view"; exit 1; }
for i in 1 2; do
  n=$(wc -l < "$L")
  sleep 1
  python tools/playtest/keys.py enter:120
  timeout 40 sh -c "until tail -n +$n \"$L\" | grep -q 'left click\|not centred\|performing\|unreachable\|No quedan'; do sleep 1; done"
  timeout 10 sh -c "until tail -n +$n \"$L\" | grep -q 'SIGUIENTE SÍMBOLO\|PISTA ACTUALIZADA'; do sleep 1; done"
done
sleep 5
tail -n +$m "$L" | grep -E "Spoke|selection: '|gesture: end" | grep -v CARL_ | cut -c1-200
