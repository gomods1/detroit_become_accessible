#!/bin/sh
# Walk to the scanner item containing $1 (B), then Enter: performs its action, or searches and finally looks
# around; prints the prompts drawn and the Actions list read at the end.
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
sh tools/playtest/select_item.sh "$1" || exit 1
n=$(wc -l < "$L"); python tools/playtest/keys.py b:80
timeout 40 sh -c "until tail -n +$n \"$L\" | grep -q 'autowalk: stop\|steer ended'; do python tools/playtest/keys.py; sleep 1; done"
sleep 2; m=$(wc -l < "$L"); python tools/playtest/keys.py enter:80
timeout 150 sh -c "until tail -n +$m \"$L\" | grep -q 'Spoke: Acciones\|iwin'; do python tools/playtest/keys.py; sleep 1; done"
tail -n +$m "$L" | grep -E "prompt 0|Spoke: Acciones|search: (gave|prompt)|perform:|iwin" | cut -c1-170
