#!/bin/sh
# Dev: deploy (unless --nodeploy), relaunch, main menu -> EXTRAS -> ENCUESTA (the CyberLife survey). Keys are the
# ones a player uses (arrows, Enter).
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
if [ "$1" = "--nodeploy" ]; then pwsh -NoProfile -File tools/playtest/restart.ps1 -Wait 5 -NoDeploy > /dev/null
else pwsh -NoProfile -File tools/playtest/restart.ps1 -Wait 5 > /dev/null; fi
for i in $(seq 1 60); do python tools/playtest/keys.py && break; sleep 2; done
timeout 120 sh -c "until grep -q \"focus: MenuMainContinueButton\|focus: QDPopupButton\" \"$L\" 2>/dev/null; do python tools/playtest/keys.py; sleep 2; done" || { echo "no main menu"; exit 1; }
grep -q "focus: QDPopupButton" "$L" && { echo "popup at launch"; exit 0; }
sleep 5
for k in right right right right; do python tools/playtest/keys.py $k; sleep 1.2; done
python tools/playtest/keys.py enter; sleep 4
for k in right right right right right; do python tools/playtest/keys.py $k; sleep 1.2; done
grep "focus:" "$L" | tail -1
python tools/playtest/keys.py enter; sleep 10
echo "survey"
