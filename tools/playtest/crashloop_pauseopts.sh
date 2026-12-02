#!/bin/sh
# Crash check for the mod's settings page in the pause menu's Options (session 28): N times: restore the session-26
# saves, launch, CONTINUAR, pause -> OPCIONES -> DETROIT ACCESS -> change the value and back -> leave Options ->
# MENÚ PRINCIPAL (the level and the pause menu's options movie are destroyed) -> CONTINUAR again (level load).
# A run is a crash when the process dies or the mod log has a CRASH line; "failed" = a step's speech never came.
# Usage: crashloop_pauseopts.sh N      (DBH_LAUNCH=direct for the exe; deploys nothing)
cd "$(dirname "$0")/../.."
N=$1
D="/s/steam/steamapps/common/Detroit Become Human/dbh_access"
L="$D/DetroitAccess.log"
S="/c/Users/Nitropc/Saved Games/Quantic Dream/Detroit Become Human/S/76561198983806636/R/INTER_3"
K="python tools/playtest/keys.py"
alive() { tasklist //FI "IMAGENAME eq DetroitBecomeHuman.exe" | grep -q Detroit; }
# waitfor <regex> <from line> <seconds>: keeps the game in front (its clock and menus only run then)
waitfor() { timeout ${3:-60} sh -c "until tail -n +$2 \"$L\" | grep -qE \"$1\"; do $K >/dev/null 2>&1; sleep 0.5; done"; }
step() {  # step <keys...> -- <regex> <seconds>
  n=$(wc -l < "$L"); keys=""
  while [ "$1" != "--" ]; do keys="$keys $1"; shift; done; shift
  $K wait400 $keys >/dev/null 2>&1
  waitfor "$1" $n ${2:-20} || { echo "no '$1' after$keys"; return 1; }
}
ok=0; crash=0; fail=0
for i in $(seq 1 "$N"); do
  pwsh -NoProfile -Command "Stop-Process -Name DetroitBecomeHuman -Force -ErrorAction SilentlyContinue"; sleep 3
  rm -rf "$S/Default-cv1-sv7" "$S/Checkpoints-cv1-sv7" && cp -rp saves/session26_start/Default-cv1-sv7 saves/session26_start/Checkpoints-cv1-sv7 "$S/"
  pwsh -NoProfile -File tools/playtest/restart.ps1 -Wait 3 -NoDeploy > /dev/null
  why=""
  waitfor "focus: MenuMainContinueButton" 1 120 || why="no main menu"
  [ -z "$why" ] && { sleep 5; step enter:150 -- "Tienes el control" 180 || why="no level"; }
  [ -z "$why" ] && { sleep 3; step esc -- "Spoke \(event\): PAUSA" 15 || why="no pause"; }
  [ -z "$why" ] && { step right wait900 right wait900 right -- "Spoke: OPCIONES" 15 || why="no OPCIONES"; }
  [ -z "$why" ] && { step enter -- "Spoke: V.*DEO" 15 || why="options not open"; }
  [ -z "$why" ] && { step right wait900 right wait900 right wait900 right wait900 right -- "Spoke: DETROIT ACCESS" 20 || why="no mod entry"; }
  [ -z "$why" ] && { step enter -- "Spoke: M.*S TIEMPO" 15 || why="mod page not open"; }
  [ -z "$why" ] && { step down -- "settings: timed_actions ->" 10 || why="no value change"; }
  [ -z "$why" ] && { step up -- "settings: timed_actions ->" 10 || why="value not restored"; }
  [ -z "$why" ] && { step esc -- "Spoke: DETROIT ACCESS" 10 || why="mod page not left"; }
  [ -z "$why" ] && { step esc -- "Spoke: REANUDAR" 10 || why="options not left"; }  # the pause menu, on REANUDAR
  [ -z "$why" ] && { step right -- "Spoke: MEN.* PRINCIPAL" 10 || why="no MENU PRINCIPAL"; }
  if [ -z "$why" ]; then
    # "AVISO. Se perderán los avances que no se hayan guardado." with CONFIRMAR focused
    step enter -- "Spoke \(event\): AVISO|focus: MenuMainContinueButton" 20 || why="main menu not reached"
    if [ -z "$why" ] && tail -n 30 "$L" | grep -q "AVISO"; then
      step enter -- "focus: MenuMainContinueButton" 60 || why="main menu not reached after the popup"
    fi
  fi
  [ -z "$why" ] && { sleep 5; step enter:150 -- "Tienes el control" 180 || why="no second level load"; }
  sleep 8
  if ! alive || grep -q "CRASH" "$L"; then
    crash=$((crash + 1)); cp "$L" "$D/crashloop_pauseopts_$i.log"; echo "run $i: CRASH ($why)"
  elif [ -n "$why" ]; then
    fail=$((fail + 1)); cp "$L" "$D/crashloop_pauseopts_fail_$i.log"; echo "run $i: failed ($why)"
  else
    ok=$((ok + 1)); echo "run $i: ok"
  fi
done
echo "summary: $ok ok, $crash crashed, $fail failed"
pwsh -NoProfile -Command "Stop-Process -Name DetroitBecomeHuman -Force -ErrorAction SilentlyContinue"
rm -rf "$S/Default-cv1-sv7" "$S/Checkpoints-cv1-sv7" && cp -rp saves/session26_start/Default-cv1-sv7 saves/session26_start/Checkpoints-cv1-sv7 "$S/"
