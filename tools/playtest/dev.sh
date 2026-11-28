#!/bin/sh
# Send a dev command to the mod (select <name>, dump) and print the log lines it produced.
D="/s/steam/steamapps/common/Detroit Become Human/dbh_access"; L="$D/DetroitAccess.log"
n=$(wc -l < "$L"); printf "%s" "$*" > "$D/dev_cmd.txt"; sleep ${W:-1.5}; tail -n +$n "$L" | grep -v trace | cut -c1-200
