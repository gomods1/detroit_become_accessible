#!/bin/sh
# 02C Partners from the chapter checkpoint to "INVESTIGA LA ESCENA DEL CRIMEN" with the player's keys: the car
# choice times out by itself, Left leaves the car, B walks to Hank (repeated: the police tape blocks the way until
# the cordon scene), the report plays. Then prints the log time of the objective. ~6 min.
# Usage: route_02c_investigate.sh [--nodeploy] ["dev command" ...]  (dev commands are sent once the level is loaded)
# NORESTART=1: the game is already at the main menu (no relaunch).
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
ND=""; [ "$1" = "--nodeploy" ] && { ND="--nodeploy"; shift; }
DBH_LAUNCH=${DBH_LAUNCH:-direct} sh tools/playtest/load_checkpoint.sh $ND ${NORESTART:+--norestart} "SOCIOS" "LLEGAN A LA ESCENA" || exit 1
for c in "$@"; do sh tools/playtest/dev.sh "$c" > /dev/null; done
front() { python tools/playtest/keys.py > /dev/null 2>&1; }
n=$(wc -l < "$L")
# The car: wait for the exit prompt (the choice before it times out on its own).
for i in $(seq 1 60); do front; sleep 2; tail -n +$n "$L" | grep -q "Spoke (event): SALIR" && break; done
sleep 1; python tools/playtest/keys.py left:400; sleep 3
# Follow Hank until the investigation starts (B only while the player has control, as a player would).
for i in $(seq 1 150); do
  front; sleep 2
  tail -n +$n "$L" | grep -q "INVESTIGA LA ESCENA DEL CRIMEN" && break
  last=$(tail -n +$n "$L" | grep -E "Spoke|autowalk: (start|stop)" | tail -1)
  echo "$last" | grep -q "autowalk: start\|Caminando" && continue
  grep "control: camera layers" "$L" | tail -1 | grep -q "layers 0, player input 1" || continue  # a scene: wait
  echo "$last" | grep -q "SIGUE AL\|Has llegado\|Detenido\|autowalk: stop\|Tienes el control\|B: ir\|Atascado" && python tools/playtest/keys.py b:100
done
tail -n +$n "$L" | grep "INVESTIGA LA ESCENA DEL CRIMEN" | head -1 | cut -c1-60 || { echo "no investigation"; exit 1; }
