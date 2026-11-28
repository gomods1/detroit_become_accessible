#!/bin/sh
# 05M "Jericho", from the checkpoint below the station escalator: walk to "Qr Code 02" (the objective helper selects
# it: B), hold EXAMINAR (Enter), then Enter for each of its two symbols (the aim assist). Ends at "PISTA ACTUALIZADA".
# Usage: route_05m_qr2.sh [--relaunch [--nodeploy]]
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
if [ "$1" = "--relaunch" ]; then sh tools/playtest/to_game.sh $2 | tail -1; sleep 4; fi
m=$(wc -l < "$L")
sh tools/playtest/go.sh "Qr Code 02" 3 > /dev/null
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
  timeout 40 sh -c "until tail -n +$n \"$L\" | grep -q 'left click\|not centred\|performing\|unreachable'; do sleep 1; done"
  timeout 10 sh -c "until tail -n +$n \"$L\" | grep -q 'SIGUIENTE SÍMBOLO\|PISTA ACTUALIZADA'; do sleep 1; done"
done
sleep 3
tail -n +$m "$L" | grep -E "Spoke|selection: '|gesture: end" | grep -v CARL_ | cut -c1-200
