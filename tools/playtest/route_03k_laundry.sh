#!/bin/sh
# 03K from the bus stop (find shelter): laundromat -> open the finished washing machine -> steal -> take -> sneak
# the hoodie (composite holds, Enter) -> take the clothes -> put the basket down. Acts like a player: B to scanner
# items, arrows for "mueve hacia ...", Enter for holds / rotations, digits for choices.
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
waitfor() { n=$(wc -l < "$L"); timeout ${2:-60} sh -c "until tail -n +$n \"$L\" | grep -aq \"$1\"; do sleep 0.3; done"; }
k() { python tools/playtest/keys.py "$@"; }
go() { sh tools/playtest/select_item.sh "$1" >/dev/null && k b && waitfor "autowalk: stop\|steer ended" ${2:-90}; sleep 1.5; }
go "Lavomatic Door Ext" 120
waitfor "prompt .*ENTRAR" 20; k enter; waitfor "hud: 'C" 60; sleep 2
go "Washing Machine Door"
# The machine offers "open" only after Kara looks at it ("mantén Q para mirar": Enter or Q).
waitfor "prompt .*ABRIR" 15 || { k q:2000; waitfor "prompt .*ABRIR" 60; }
sleep 0.5; k up:150
waitfor "choices: 2 read" 60; sleep 1; k 1
waitfor "prompt .*COGER (Washing" 90; sleep 0.5; k up:150
waitfor "prompt .*mant.n E" 90; sleep 0.5; k enter
waitfor "prompt .*mant.n Espacio" 90; sleep 0.5; k enter
waitfor "prompt .*COGER (Clothe" 60; sleep 0.5; k down:150; sleep 3
go "Drop Basket"
waitfor "prompt .*DEJAR" 20; sleep 0.5; k enter
waitfor "iwin" 30; echo "clothes done"
