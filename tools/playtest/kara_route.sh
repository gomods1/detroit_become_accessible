#!/bin/sh
# Chapter 3 (Kara, "A New Home") route with blind controls, up to taking the trash out. $1 = --nodeploy to skip deploy.
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
powershell -NoProfile -Command "Stop-Process -Name DetroitBecomeHuman -Force -ErrorAction SilentlyContinue"; sleep 4
sh tools/playtest/to_game.sh $1 | tail -1
sh tools/playtest/goto_item.sh "Todd," 25
n=$(wc -l < "$L"); timeout 150 sh -c "until tail -n +$n \"$L\" | grep -q 'ESCANEAR TU ENTORNO'; do sleep 2; done"; sleep 3
python tools/playtest/keys.py rmb:3000; sleep 4
# Game order (verified 2026-11-25): clean the kitchen pile, take the kitchen can, collect the bar and TV piles.
sh tools/playtest/use_item.sh "RDCGarbage Kitchen"
sh tools/playtest/use_item.sh "RDCTrash Bin"
sh tools/playtest/use_item.sh "RDCGarbage Bar"
sh tools/playtest/use_item.sh "RDCGarbage TV" || sh tools/playtest/use_item.sh "RDCGarbage TV"
echo "kara route done"
