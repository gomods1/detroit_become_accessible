#!/bin/sh
# In the Actions view, Tab to the entry containing $1 and press Enter; wait for the outcome.
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
found=
for v in 1 2 3 4; do
  o=$(W=1.5 sh tools/playtest/k.sh pgdn | grep "Spoke: ")
  if echo "$o" | grep -q "Spoke: Acciones"; then echo "$o" | grep -q "$1" && found=1; break; fi
done
for i in $(seq 1 20); do
  [ -n "$found" ] && break
  o=$(W=1 sh tools/playtest/k.sh tab | grep "Spoke: " | tail -1)
  echo "$o" | grep -q "$1" && { found=1; break; }
  echo "$o" | grep -q " 1 / " && [ $i -gt 1 ] && break
done
[ -z "$found" ] && { echo "no action: $1"; exit 1; }
m=$(wc -l < "$L"); python tools/playtest/keys.py enter:100
timeout 90 sh -c "until tail -n +$m \"$L\" | grep -q 'iwin\|ilose\|search: gave up'; do python tools/playtest/keys.py; sleep 1; done"
sleep 2; tail -n +$m "$L" | grep -E "perform:|iwin|ilose|gave up|hud:" | cut -c1-160
