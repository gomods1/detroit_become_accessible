#!/bin/sh
# Select the first scanner item (any category) whose name contains $1, through the mod's dev command channel.
cd "$(dirname "$0")/../.."
D="/s/steam/steamapps/common/Detroit Become Human/dbh_access"
L="$D/DetroitAccess.log"
tasklist | grep -qi detroit || { echo "game not running"; exit 2; }
python tools/playtest/keys.py || exit 2
n=$(wc -l < "$L")
printf 'select %s' "$1" > "$D/dev_cmd.txt"
sleep 1.5
tail -n +$n "$L" | grep -q "nothing matches" && { echo "not found: $1"; exit 1; }
tail -n +$n "$L" | grep "Spoke: " | tail -1 | cut -c22-
