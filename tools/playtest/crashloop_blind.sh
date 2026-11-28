#!/bin/sh
# Crash hunt without the mod's menu reading (dev flag no_abc: no focus lines in the log). Same route as
# crashloop.sh, driven by fixed key counts and delays: main menu -> CAPITULOS (2 x right) -> chapter number $2
# (1 = first; A LA FUGA = 12) -> first checkpoint -> GUARDAR -> level load. A run counts as loaded when the level's
# sequences start (native hook, independent of the AS3 patch).
# Usage: crashloop_blind.sh N 12 0401K
cd "$(dirname "$0")/../.."
N=$1; IDX=$2; SEQ=$3
D="/s/steam/steamapps/common/Detroit Become Human/dbh_access"
L="$D/DetroitAccess.log"
K="python tools/playtest/keys.py"
alive() { tasklist //FI "IMAGENAME eq DetroitBecomeHuman.exe" | grep -q Detroit; }
pwsh -NoProfile -Command "Stop-Process -Name DetroitBecomeHuman -Force -ErrorAction SilentlyContinue"; sleep 3
pwsh -NoProfile -File mod/deploy.ps1 > /dev/null || exit 1
ok=0; crash=0; fail=0
for i in $(seq 1 "$N"); do
  pwsh -NoProfile -File tools/playtest/restart.ps1 -Wait 3 -NoDeploy > /dev/null
  timeout 150 sh -c "until grep -q 'sMenuChloe01' \"$L\" 2>/dev/null; do $K >/dev/null 2>&1; sleep 2; done"
  sleep 10
  $K right:120; sleep 2.2; $K right:120; sleep 2.2; $K enter:150; sleep 4
  for j in $(seq 2 "$IDX"); do $K right:120; sleep 2.2; done
  $K enter:150; sleep 6; $K enter:150; sleep 4; $K enter:150
  timeout 120 sh -c "until grep -q 'CRASH\|scenes: sequence $SEQ' \"$L\"; do sleep 2; done"
  sleep 3
  if grep -q "CRASH" "$L" || ! alive; then
    crash=$((crash + 1)); cp "$L" "$D/crashloop_blind_$i.log"; echo "run $i: CRASH"
  elif grep -q "scenes: sequence $SEQ" "$L"; then
    ok=$((ok + 1)); echo "run $i: loaded"
  else
    fail=$((fail + 1)); echo "run $i: failed (no $SEQ sequence)"
  fi
done
echo "summary: $ok loaded, $crash crashed, $fail failed"
pwsh -NoProfile -Command "Stop-Process -Name DetroitBecomeHuman -Force -ErrorAction SilentlyContinue"
