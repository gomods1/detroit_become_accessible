#!/bin/sh
# Select a scanner item by name part, walk to it (B), wait until the walk ends, then press Enter (perform / search).
# Prints the mod's spoken lines and walk/search events. Usage: go.sh "Name part" [wait_after_enter_s]
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
n=$(wc -l < "$L")
sh tools/playtest/select_item.sh "$1" || exit 1
python tools/playtest/keys.py b
sleep 2
timeout 60 sh -c "until tail -n +$n \"$L\" | grep -q 'autowalk: stop\|facing: steer ended'; do sleep 1; done"
sleep 1.5
python tools/playtest/keys.py enter
sleep ${2:-8}
tail -n +$((n+1)) "$L" | grep -E "Spoke|autowalk: stop|approach|route|search:|perform|subtitle|hud:" | cut -c1-200
