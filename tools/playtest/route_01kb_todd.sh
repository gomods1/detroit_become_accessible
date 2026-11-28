#!/bin/sh
# Ch 01KB, Todd's room chores from the "bathroom done" checkpoint, with the mod's generic flow (select, B, Enter).
cd "$(dirname "$0")/../.."
for it in "Todd Window" "Todd Room Guitar" "Todd Furniture" "Todd Bed" "Todd Bed Table" "Todd Sleeping Pills"; do
  echo "== $it"
  timeout 200 sh tools/playtest/use_item.sh "$it" | grep -E "perform:|iwin|ilose|gave up|not found" | cut -c1-150
  sleep 3
done
# The pills close-up ends with a "put back" drag.
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
timeout 20 sh -c "until tail -5 \"$L\" | grep -q \"Spoke (event): ratón hacia arriba\"; do python tools/playtest/keys.py; sleep 1; done" && python tools/playtest/keys.py enter:80
sleep 4
