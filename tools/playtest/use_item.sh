#!/bin/sh
# Blind step: select the scanner item containing $1, walk there (B), press Enter (performs it, searching around the
# place if its prompt is not drawn). Prints the outcome.
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
sh tools/playtest/select_item.sh "$1" || exit 1
n=$(wc -l < "$L")
python tools/playtest/keys.py b:100
timeout 60 sh -c "until tail -n +$n \"$L\" | grep -q 'autowalk: stop\|steer ended'; do python tools/playtest/keys.py; sleep 1; done"
sleep 2
m=$(wc -l < "$L")
python tools/playtest/keys.py enter:100
timeout 90 sh -c "until tail -n +$m \"$L\" | grep -q 'iwin\|ilose\|search: gave up\|gesture: end'; do python tools/playtest/keys.py; sleep 1; done"
sleep 3
tail -n +$m "$L" | grep -E "perform:|search:|iwin|ilose|hud:" | cut -c1-160
tail -n +$m "$L" | grep -q "iwin" && exit 0
echo "nothing performed"; exit 1
