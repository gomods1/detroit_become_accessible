#!/bin/sh
# Player-keys selection (no dev channel): PageDown until the scanner category whose spoken name starts with $1
# ("Lugares", "Objetos", "Personajes", "Acciones"), then Tab until the spoken item contains $2.
# Usage: pick.sh Lugares "Prepare Place Carl"
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
last() { tail -n +$1 "$L" | grep "Spoke: " | tail -1 | sed "s/^.*Spoke: //"; }
for i in 1 2 3 4 5 6; do
  n=$(wc -l < "$L"); python tools/playtest/keys.py pgdn >/dev/null || exit 2; sleep 1.6
  s=$(last $n); case "$s" in "$1"*) break;; esac
done
case "$s" in "$1"*) ;; *) echo "no category $1"; exit 1;; esac
echo "$s" | grep -q "$2" && { echo "$s"; exit 0; }
for i in $(seq 1 40); do
  n=$(wc -l < "$L"); python tools/playtest/keys.py tab >/dev/null; sleep 1.2
  s=$(last $n); echo "$s" | grep -q "$2" && { echo "$s"; exit 0; }
done
echo "not found: $2"; exit 1
