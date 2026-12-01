#!/bin/sh
# 06CB Eden Club memory chain from the "ABANDONA LA ESCENA DEL CRIMEN" checkpoint, played by bot.py with the keys a
# player uses after each spoken line (digits for choices, O, Enter, arrows, Backspace). Dev stand-in for a player:
# after each memory the next witness is picked with the dev channel (devnext: the player decides that from the area
# the game names; the test only knows the answer from the level's Lua).
# Usage: route_06cb_chain.sh [--nodeploy | --here]   (log of spoken lines in $TMP/06cb_chain.txt)
#   --here: the "1: CONTINUA / 2: DEJALO" choice is already on screen (no reload).
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
ok=""
if [ "$1" = "--here" ]; then (sleep 2; python tools/playtest/keys.py 1:120 wait16000 o) & shift; ok=1; fi
for i in 1 2 3; do
  [ -n "$ok" ] && break
  if sh tools/playtest/load_checkpoint.sh $1 "CLUB ED" "ABANDONA" | tail -1 | grep -q loaded; then ok=1; break; fi
  set -- --nodeploy  # deploy once only
done
[ -n "$ok" ] || { echo "checkpoint not loaded"; exit 1; }
WIT="select EWitness 02|select EWitness 08|select EWitness 10|select EWitness 18|select EWitness 19"
python tools/playtest/bot.py --timeout 2400 --until "MISIÓN FALLIDA|SANGRE AZUL|ALMACÉN|HUYÓ" --devseq "$WIT" \
  "CONTINÚA. 2: DÉJALO=>1 wait16000 o" \
  "Para el objetivo: (EWitness|ETalk)=>enter" \
  "1: HABLAR=>1" \
  "Pulsa O para oír=>wait3000 o" \
  "1: PREGUNTAR A HANK=>1" \
  "SONDEAR( \(.*\))?, flecha arriba=>up" \
  "SONDEAR, mantén Q=>wait1500 enter" \
  "Memoria de vídeo\.=>wait1500 enter" \
  "Se ve al sospechoso\. Intro=>wait1000 enter" \
  "No hay nada que marcar=>wait1000 bksp" \
  "HAS ENCONTRADO LA POS=>wait4000 bksp arm" \
  "Tienes el control\.=>wait1500 devnext wait7000 enter" \
  "NO ESTÁ A LA VISTA=>wait3000 bksp" \
  "ESCANEAR, pulsa Intro=>enter" | tee "${TMP:-/tmp}/06cb_chain.txt"
