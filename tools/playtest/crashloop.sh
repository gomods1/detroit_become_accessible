#!/bin/sh
# Crash hunt: N times relaunch the game and load a checkpoint from the chapter menu (the menus' movies are destroyed
# then: the AS3 GC crash exe+0x10543a0 happened there). Prints one line per run (loaded / CRASH / failed) and keeps
# each crashed run's log as dbh_access/crashloop_<i>.log.
# Usage: crashloop.sh N "A LA FUGA" "." [--nodeploy]
cd "$(dirname "$0")/../.."
N=$1; CH=$2; CP=$3; ND=$4
D="/s/steam/steamapps/common/Detroit Become Human/dbh_access"
L="$D/DetroitAccess.log"
pwsh -NoProfile -Command "Stop-Process -Name DetroitBecomeHuman -Force -ErrorAction SilentlyContinue"; sleep 3
[ "$ND" = "--nodeploy" ] || pwsh -NoProfile -File mod/deploy.ps1 > /dev/null || exit 1
ok=0; crash=0; fail=0
for i in $(seq 1 "$N"); do
  out=$(timeout 420 sh tools/playtest/load_checkpoint.sh --nodeploy "$CH" "$CP" 2>&1 | tail -1)
  sleep 2
  w=$(grep -c -E "gcwatch: (BLOCKED|skipped)" "$L")
  [ "$w" -gt 0 ] && cp "$L" "$D/crashloop_blocked_$i.log" && echo "run $i: $w pushes blocked by gcwatch"
  if grep -q "CRASH" "$L"; then
    crash=$((crash + 1)); cp "$L" "$D/crashloop_$i.log"; echo "run $i: CRASH ($(grep -m1 'CRASH' "$L" | cut -c1-120))"
  elif echo "$out" | grep -q "loaded"; then
    ok=$((ok + 1)); echo "run $i: loaded"
  else
    fail=$((fail + 1)); echo "run $i: failed ($out)"
  fi
done
echo "summary: $ok loaded, $crash crashed, $fail failed"
pwsh -NoProfile -Command "Stop-Process -Name DetroitBecomeHuman -Force -ErrorAction SilentlyContinue"
