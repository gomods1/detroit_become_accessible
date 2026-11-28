#!/bin/sh
# Wait (max ${T:-60} s) until the mod logs a new spoken event / prompt / objective, then print the new lines.
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
n=$(wc -l < "$L")
timeout ${T:-60} sh -c "until tail -n +$((n+1)) \"$L\" | grep -q '${P:-Spoke (event)\|Spoke: }'; do sleep 1; done"
sleep 1
tail -n +$((n+1)) "$L" | grep -E "${G:-Spoke|subtitle|hud:|perform|choice}" | cut -c1-200
