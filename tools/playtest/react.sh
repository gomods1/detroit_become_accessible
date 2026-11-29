#!/bin/sh
# Player stand-in: for each "PATTERN=>KEYS" argument, wait (max ${T:-120} s, keeping the game in front) until a new
# log line matches PATTERN, then send KEYS (keys.py syntax, space-separated) and print the lines logged meanwhile.
# Usage: react.sh "CONTINÚA=>1" "Para el objetivo: EWitness=>b" "Has llegado=>enter"
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
for step in "$@"; do
  pat="${step%%=>*}"; keys="${step#*=>}"
  n=$(wc -l < "$L")
  if ! timeout ${T:-120} sh -c "until tail -n +$((n+1)) \"$L\" | grep -q \"$pat\"; do python tools/playtest/keys.py >/dev/null 2>&1; sleep 0.5; done"; then
    echo "TIMEOUT waiting for: $pat"; tail -n +$((n+1)) "$L" | grep -E "Spoke|choices" | cut -c1-200; exit 1
  fi
  tail -n +$((n+1)) "$L" | grep -E "${G:-Spoke|subtitle|hud:|choices:.*read}" | cut -c1-200
  sleep ${D:-0.4}
  echo ">>> $keys"
  python tools/playtest/keys.py $keys
done
