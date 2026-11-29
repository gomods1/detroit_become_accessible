#!/bin/sh
# 05K reset branch, memory phase: recover memories in a fixed order (each one sets Kara's name one level more
# legible; 2026-11-29: books 30 %, hall mirror 50 %, coat 60 %, whisky 80 %), as a player would: walk (B), Enter to
# search, hold Q on a look hint, perform the follow-up prompts heard ("MIRAR (No Memory Hall Mirror), flecha
# arriba", "OBSERVAR, flecha arriba") with Enter. Run after route_05k_memory.sh. Usage: route_05k_memories.sh [names...]
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
[ $# -gt 0 ] || set -- "No Memory Pipe" "No Memory Books" "No Memory Bath Mirror" "No Memory Hall Mirror" "Coat Alice" "No Memory Whisky Glass"
for item in "$@"; do
  echo "== $item"
  n=$(wc -l < "$L")
  timeout 280 sh tools/playtest/look_at.sh "$item" 6 > /dev/null 2>&1
  # Follow-up prompts: one naming the item, or a bare one ("OBSERVAR, flecha arriba"), announced after the action.
  for i in 1 2 3; do
    m=$(wc -l < "$L")
    last=$(tail -n +$n "$L" | grep -a "Spoke (event): " | tail -1 | sed 's/.*Spoke (event): //')
    case "$last" in
      *"($item)"*|[!\(]*", flecha"*) python tools/playtest/keys.py enter
        timeout 25 sh -c "until tail -n +$m \"$L\" | grep -q 'iwin\|ilose'; do python tools/playtest/keys.py > /dev/null; sleep 1; done"
        sleep 5 ;;
      *) break ;;
    esac
  done
  timeout 20 sh -c "until tail -n +$n \"$L\" | grep -q 'legible al'; do python tools/playtest/keys.py > /dev/null; sleep 1; done"
  tail -n +$n "$L" | grep -a "hud: 'Texto\|SEQ:\|route: room plan\|perform: '" | cut -c1-150 | tail -6
done
n=$(wc -l < "$L"); python tools/playtest/keys.py o
timeout 15 sh -c "until tail -n +$n \"$L\" | grep -q 'TIEMPO'; do sleep 1; done"; tail -n +$n "$L" | grep -a "TIEMPO" | tail -1
