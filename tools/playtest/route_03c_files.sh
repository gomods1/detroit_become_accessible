#!/bin/sh
# Dev route, player keys only: 03C checkpoint "Entra y escucha" (Fowler's office) -> Hank -> the 3 dialogue choices
# (2, 2, 2) -> Tab to "Computer Connor" -> Enter (sit) -> 4 (start working) -> Enter (access the terminal).
# Run after tools/playtest/to_game.sh. Each step waits for its log line.
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
k() { python tools/playtest/keys.py "$@"; }
waitfor() { timeout "${2:-60}" sh -c "until tail -n +$N \"$L\" | grep -q \"$1\"; do sleep 1; done" || { echo "timeout: $1"; exit 1; }; }
mark() { N=$(wc -l < "$L"); }
view() { for i in 1 2 3 4; do mark; k pgdn; sleep 1.3; tail -n +$N "$L" | grep -q "Spoke: $1" && return 0; done; return 1; }
pick() { for i in $(seq 1 ${2:-15}); do mark; k tab; sleep 1; tail -n +$N "$L" | grep -q "Spoke: $1" && return 0; done; return 1; }
view Personajes && pick "Hank," 10 || exit 1
mark; k b
[ "$1" = "--from-choices" ] || true
waitfor "choices: [0-9] read" 120
for r in 1 2 3; do sleep 2; mark; k 2; waitfor "choices: [0-9] read\|ANALIZA LOS ARCHIVOS" 60; done
sleep 3
view Objetos && pick "Computer Connor" 15 || exit 1
mark; k enter
waitfor "Elegido\|choices: [0-9] read" 90
sleep 2; mark; k 4
waitfor "ACCEDER" 60
sleep 1; mark; k enter
waitfor "policeworks page" 30
echo "terminal open"
