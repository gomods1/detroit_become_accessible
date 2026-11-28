#!/bin/sh
# Fast crash hunt (AS3 GC crash exe+0x10543a0 at a menu movie's destruction): in one game session, open the chapter
# menu, open a chapter's flowchart, back out with Escape, N times. The game must already be at the main menu
# (to_game.sh / restart.ps1). Prints "cycle i: ok" / "CRASH" and stops at the first crash.
# Usage: menucycle.sh N ["A LA FUGA"]
cd "$(dirname "$0")/../.."
N=$1; CH=${2:-A LA FUGA}
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
K="python tools/playtest/keys.py"
focus() { grep "focus:" "$L" | tail -1; }
alive() { tasklist //FI "IMAGENAME eq DetroitBecomeHuman.exe" | grep -q Detroit; }
for i in $(seq 1 "$N"); do
  # Main menu -> CAPITULOS
  for j in 1 2 3 4 5; do focus | grep -q "CAP" && break; $K right:120; sleep 2; done
  $K enter:150; sleep 4
  for j in $(seq 1 20); do focus | grep -q "$CH" && break; $K right:120; sleep 1.5; done
  d0=$(grep -c "destroyed" "$L")
  $K enter:150; sleep 5          # flowchart opens
  $K esc:150; sleep 4            # back to the chapter list
  $K esc:150; sleep 4            # back to the main menu
  if grep -q "CRASH" "$L" || ! alive; then echo "cycle $i: CRASH"; exit 1; fi
  echo "cycle $i: ok ($(( $(grep -c destroyed "$L") - d0 )) movies destroyed)"
done
