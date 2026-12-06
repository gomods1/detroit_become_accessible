#!/bin/sh
# Relaunch (deploying the current build unless --nodeploy) and load a chapter checkpoint through the menus:
# main menu -> CAPITULOS -> chapter whose label contains $1 -> flowchart checkpoint whose label contains $2 ->
# "save progress" popup (first button) -> wait until the level is loaded.
# Usage: load_checkpoint.sh [--nodeploy] "NOCHE DE TORMENTA" "TODD SE ENFADA"
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
ND=""; [ "$1" = "--nodeploy" ] && { ND="-NoDeploy"; shift; }
# --norestart: the game is already at the main menu (dev settings made there are kept).
NR=""; [ "$1" = "--norestart" ] && { NR=1; shift; }
[ -z "$NR" ] && pwsh -NoProfile -File tools/playtest/restart.ps1 -Wait 3 $ND > /dev/null
for i in $(seq 1 40); do python tools/playtest/keys.py 2>/dev/null && break; sleep 2; done
timeout 120 sh -c "until grep -q \"focus: MenuMainContinueButton\" \"$L\" 2>/dev/null; do python tools/playtest/keys.py >/dev/null 2>&1; sleep 2; done" || { echo "no main menu"; exit 1; }
sleep 5
focus() { grep "focus:" "$L" | tail -1; }
# The CyberLife survey popup can open over the main menu at launch: answer NO (right, Enter).
if focus | grep -q "QDPopupButton"; then python tools/playtest/keys.py wait400 right:120; sleep 2; python tools/playtest/keys.py wait400 enter:150; sleep 4; fi
# Main menu: CONTINUAR, NUEVA HISTORIA, CAPITULOS ... laid out horizontally.
for i in 1 2 3 4; do focus | grep -q "CAP" && break; python tools/playtest/keys.py wait400 right:120; sleep 2.2; done
focus | grep -q "CAP" || { echo "no CAPITULOS"; exit 1; }
python tools/playtest/keys.py wait400 enter:150; sleep 4
for i in $(seq 1 30); do focus | grep -q "$1" && break; python tools/playtest/keys.py wait400 right:120; sleep 2.2; done
focus | grep -q "$1" || { echo "chapter not found: $1"; exit 1; }
python tools/playtest/keys.py wait400 enter:150; sleep 6
# Flowchart: the first checkpoint is focused; right/left pan between checkpoints.
for i in $(seq 1 12); do focus | grep -q "$2" && break; python tools/playtest/keys.py wait400 right:120; sleep 2.2; done
focus | grep -q "$2" || { echo "checkpoint not found: $2"; exit 1; }
n=$(wc -l < "$L")
python tools/playtest/keys.py wait400 enter:150; sleep 4
tail -n +$n "$L" | grep -q "SurveyPopup\|MENU_SURVEY" && { python tools/playtest/keys.py wait400 enter:150; sleep 2; }
timeout 180 sh -c "until tail -n +$n \"$L\" | grep -q \"GLOBAL_LOADING_BARPMU.QDF_hide\"; do python tools/playtest/keys.py >/dev/null 2>&1; sleep 2; done" || { echo "level did not load"; exit 1; }
sleep 5
echo "loaded: $1 / $2"
