#!/bin/sh
# 05M "Jericho": relaunch (deploying unless --nodeploy), CONTINUAR, check the symbol (Enter: COMPROBAR SÍMBOLO),
# walk to the subway graffiti "QRCode 01Subway" and hold EXAMINAR (Enter) to open its symbol search view, then press
# Enter once more (the mod's aim assist). Prints the mod's selection / speech lines.
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
sh tools/playtest/to_game.sh $1 | tail -1
timeout 150 sh -c "until grep -q 'COMPROBAR SÍMBOLO' \"$L\"; do sleep 3; done" || { echo "no symbol prompt"; exit 1; }
sleep 5
W=6 sh tools/playtest/k.sh enter:150 > /dev/null
sh tools/playtest/select_item.sh "QRCode 01" > /dev/null
m=$(wc -l < "$L")
python tools/playtest/keys.py b
# The walk ends at the graffiti; its EXAMINAR prompt can come a few seconds later (after a look-around).
timeout 40 sh -c "until tail -n +$m \"$L\" | grep -q 'Spoke (event): EXAMINAR'; do sleep 1; done" || { echo "no EXAMINAR"; exit 1; }
sleep 1
python tools/playtest/keys.py enter:120
timeout 20 sh -c "until tail -n +$m \"$L\" | grep -q 'Vista de búsqueda'; do sleep 1; done" || { echo "no search view"; exit 1; }
n=$(wc -l < "$L")
sleep 1
python tools/playtest/keys.py enter:120
sleep ${AIMWAIT:-20}
tail -n +$n "$L" | grep -E "selection|Spoke|perform|gesture: end|hud:" | cut -c1-200
