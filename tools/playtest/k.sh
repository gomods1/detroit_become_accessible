#!/bin/sh
# Send keys (keys.py syntax), wait ${W:-2} s, print the mod lines logged meanwhile (spoken lines + key events).
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
n=$(wc -l < "$L")
python tools/playtest/keys.py "$@"
sleep ${W:-2}
tail -n +$((n+1)) "$L" | grep -E "${G:-Spoke|scanner|autowalk|perform|prompt|show:|focus:}" | cut -c1-${C:-220}
