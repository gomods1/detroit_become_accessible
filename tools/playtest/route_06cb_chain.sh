#!/bin/sh
# 06CB Eden Club memory chain from the "ABANDONA LA ESCENA DEL CRIMEN" checkpoint, played by bot.py with the keys a
# player uses after each spoken line (digits for choices, O, Enter, arrows, Backspace). Dev stand-in for a player.
# Usage: route_06cb_chain.sh [--nodeploy]   (log of spoken lines in $TMP/06cb_chain.txt)
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
ok=""
for i in 1 2 3; do
  if sh tools/playtest/load_checkpoint.sh $1 "CLUB ED" "ABANDONA" | tail -1 | grep -q loaded; then ok=1; break; fi
  set -- --nodeploy  # deploy once only
done
[ -n "$ok" ] || { echo "checkpoint not loaded"; exit 1; }
python tools/playtest/bot.py --timeout 2400 --until "MISIÓN FALLIDA|SANGRE AZUL|ALMACÉN|HUYÓ" \
  "CONTINÚA. 2: DÉJALO=>1 wait16000 o" \
  "Para el objetivo: (EWitness|ETalk)=>enter" \
  "1: HABLAR=>1" \
  "Pulsa O para oír=>wait3000 o" \
  "1: PREGUNTAR A HANK=>1" \
  "SONDEAR \(.*flecha arriba=>up" \
  "SONDEAR, mantén Q=>wait1500 enter" \
  "Memoria de vídeo\.=>wait1500 enter" \
  "HAS ENCONTRADO LA POS=>wait4000 bksp" \
  "NO ESTÁ A LA VISTA=>wait3000 bksp" \
  "ESCANEAR, pulsa Intro=>enter" | tee "${TMP:-/tmp}/06cb_chain.txt"
