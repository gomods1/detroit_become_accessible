#!/bin/sh
# Investigate a clue: go.sh to it, then press Enter on each new prompt for up to $2 s (default 25), printing results.
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
n=$(wc -l < "$L")
sh tools/playtest/go.sh "$1" 4 >/dev/null
end=$(( $(date +%s) + ${2:-25} )); lastp=$(grep -c "^.*prompt 0" "$L")
while [ $(date +%s) -lt $end ]; do
  p=$(grep -c "^.*prompt 0" "$L")
  if [ "$p" -gt "$lastp" ]; then lastp=$p; grep "^.*prompt 0" "$L" | tail -1 | grep -q -E "para mirar'" || { sleep 1.5; python tools/playtest/keys.py enter:100; }; fi
  sleep 0.5
done
tail -n +$((n+1)) "$L" | grep -E "hud:|perform|search: gave|choices:" | cut -c1-170
