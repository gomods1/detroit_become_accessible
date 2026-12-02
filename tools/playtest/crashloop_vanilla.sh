#!/bin/sh
# Load-crash measurement on the CONTINUAR route, with or without the mod. N times: launch through Steam, wait for the
# main menu, Enter (CONTINUAR is focused by default: the first Enter both shows the menu and continues, verified
# 2026-11-28 without the mod), wait for the level. A run is a crash when the process dies, the game's own crash
# handler writes a new <GUID>.dmp into the game folder, or (mod present) the mod log has a CRASH line.
# Vanilla: move dinput8.dll out of the game folder first. Mod: deploy the build first; dev flags in
# dbh_access/dev_flags.txt apply. A screenshot per run goes to shots/loop_<i>.png.
# Usage: crashloop_vanilla.sh N [label]
cd "$(dirname "$0")/../.."
N=$1; LABEL=${2:-run}
G="/s/steam/steamapps/common/Detroit Become Human"
L="$G/dbh_access/DetroitAccess.log"
MOD=0; [ -f "$G/dinput8.dll" ] && MOD=1
echo "mode: $([ $MOD = 1 ] && echo "mod (flags: $(cat "$G/dbh_access/dev_flags.txt" 2>/dev/null | tr '\n' ' '))" || echo vanilla)"
K="python tools/playtest/keys.py"
alive() { tasklist //FI "IMAGENAME eq DetroitBecomeHuman.exe" | grep -q Detroit; }
dumps() { ls "$G"/*.dmp 2>/dev/null | wc -l; }
ok=0; crash=0
for i in $(seq 1 "$N"); do
  pwsh -NoProfile -Command "Stop-Process -Name DetroitBecomeHuman -Force -ErrorAction SilentlyContinue"; sleep 4
  d0=$(dumps)
  if [ "$DBH_LAUNCH" = "direct" ]; then  # Steam busy elsewhere: the exe directly
    pwsh -NoProfile -Command '$env:SteamAppId="1222140"; $env:SteamGameId="1222140"; Start-Process -FilePath "S:\steam\steamapps\common\Detroit Become Human\DetroitBecomeHuman.exe" -WorkingDirectory "S:\steam\steamapps\common\Detroit Become Human"'
  else
    pwsh -NoProfile -Command 'Start-Process "steam://rungameid/1222140"'
  fi
  for j in $(seq 1 45); do alive && break; sleep 2; done
  for j in $(seq 1 30); do python tools/playtest/keys.py focusclick >/dev/null 2>&1 && break; sleep 2; done  # input focus
  sleep 45                       # intro logos + main menu
  $K >/dev/null 2>&1; sleep 2
  $K enter:150; sleep 75         # CONTINUAR + level load
  python tools/playtest/shot.py "loop_$i" >/dev/null 2>&1
  sleep 10
  logcrash=0; [ $MOD = 1 ] && grep -q "CRASH" "$L" && logcrash=1
  if ! alive || [ "$(dumps)" -gt "$d0" ] || [ $logcrash = 1 ]; then
    crash=$((crash + 1)); echo "run $i: CRASH"
    [ $MOD = 1 ] && cp "$L" "$G/dbh_access/crash_${LABEL}_$i.log"
  else ok=$((ok + 1)); echo "run $i: alive"; fi
done
echo "summary ($LABEL): $ok alive, $crash crashed"
pwsh -NoProfile -Command "Stop-Process -Name DetroitBecomeHuman -Force -ErrorAction SilentlyContinue"
