#!/bin/sh
# Blind autoplay for N seconds: answer each new choice batch with key $2 (default 1), press Enter on each new prompt.
# Usage: autoplay.sh seconds [choiceKey]
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
cd "$(dirname "$0")/../.."
end=$(( $(date +%s) + $1 )); key=${2:-1}
lastc=$(grep -c "choices:" "$L"); lastp=$(grep -c "^.*prompt " "$L")
while [ $(date +%s) -lt $end ]; do
  c=$(grep -c "choices:" "$L"); p=$(grep -c "^.*prompt " "$L")
  if [ "$c" -gt "$lastc" ]; then lastc=$c; sleep 0.8; python tools/playtest/keys.py $key:120; fi
  if [ "$p" -gt "$lastp" ]; then lastp=$p; grep "^.*prompt " "$L" | tail -1 | grep -q -E "para mirar|: 'mantén Q'" || { sleep 0.3; python tools/playtest/keys.py enter:100; }; fi
  sleep 0.4
done
