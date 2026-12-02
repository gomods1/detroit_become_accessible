#!/bin/sh
# Send keys (keys.py syntax), wait ${W:-2} s (P=1: then pause the game), print the mod lines logged meanwhile (spoken lines + key events).
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
n=$(wc -l < "$L")
python tools/playtest/keys.py "$@"
sleep ${W:-2}
[ -n "$P" ] && python tools/playtest/keys.py away  # P=1: terminal in front afterwards (game clock paused)
tail -n +$((n+1)) "$L" | grep -E "${G:-Spoke|scanner|autowalk|perform|prompt|show:|focus:}" | cut -c1-${C:-220}
