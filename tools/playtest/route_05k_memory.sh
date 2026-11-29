#!/bin/sh
# 05K reset branch, from CONTINUAR ("obey your new master", Kara in the basement) to the memory phase (countdown
# running, Kara in the storeroom with the torso put down). Player keys only (B, Enter) plus dev "select" to reach
# scanner items quickly (the player would use Page Up / Page Down / Tab). Usage: route_05k_memory.sh [--relaunch]
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
[ "$1" = "--relaunch" ] && sh tools/playtest/to_game.sh && sleep 5
since() { tail -n +"$1" "$L"; }
wait_for() { timeout "$2" sh -c "until tail -n +$3 \"$L\" | grep -q \"$1\"; do sleep 1; done"; }
step() { echo "== $1"; }

step "1 basement -> Luther (B)"
n=$(wc -l < "$L"); python tools/playtest/keys.py b
wait_for 'autowalk: stop (within\|steer ended' 150 $n || echo "  walk did not end"
sleep 2
step "2 plate (Enter until COGER performed)"
n=$(wc -l < "$L")
for i in 1 2 3 4 5; do
  python tools/playtest/keys.py enter
  wait_for 'COGER (Reset Plate).*kind' 25 $n && break
done
step "3 tray: walk upstairs, approach Zlatko, DEJAR"
sh tools/playtest/dev.sh select "Reset Workshop Tray" > /dev/null
n=$(wc -l < "$L"); python tools/playtest/keys.py b
wait_for 'autowalk: stop' 90 $n
sh tools/playtest/dev.sh select Zlatko > /dev/null
n=$(wc -l < "$L"); python tools/playtest/keys.py b
wait_for 'DEJAR' 20 $n; sleep 0.8; python tools/playtest/keys.py enter
wait_for 'DEJAR.*kind' 30 $n || echo "  DEJAR not performed"
step "4 torso"
wait_for 'LLEVA LA CARCASA' 90 $n
sh tools/playtest/go.sh "Workshop Bust" 3 > /dev/null
n=$(wc -l < "$L"); wait_for 'TIEMPO RESTANTE' 60 $n
step "5 storeroom table"
sh tools/playtest/dev.sh select "Reset Storeroom Bust" > /dev/null
n=$(wc -l < "$L"); python tools/playtest/keys.py b
wait_for 'autowalk: stop (within\|search: gave' 90 $n; sleep 1.5; python tools/playtest/keys.py enter
wait_for 'QUIÉN ES LA PEQUEÑA' 40 $n && echo "memory phase" || echo "  memory phase not reached"
