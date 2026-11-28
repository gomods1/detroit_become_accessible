#!/bin/sh
# Deploy (unless --nodeploy), relaunch, wait for the main menu's CONTINUAR focus, press Enter (retrying until the
# loading screen appears), then wait until the level is loaded ("hud: '100%'").
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
if [ "$1" = "--nodeploy" ]; then pwsh -NoProfile -File tools/playtest/restart.ps1 -Wait 5 -NoDeploy > /dev/null
else pwsh -NoProfile -File tools/playtest/restart.ps1 -Wait 5 > /dev/null; fi
# Focus the game as soon as its window exists (the game only advances while in front; keys must never go to the
# terminal), and keep it focused while waiting for the menu.
for i in $(seq 1 60); do python tools/playtest/keys.py && break; sleep 2; done
# The CyberLife survey popup ("SI" focused) can come first at launch: answer NO (right, Enter).
timeout 120 sh -c "until grep -q \"focus: MenuMainContinueButton\" \"$L\" 2>/dev/null; do python tools/playtest/keys.py; if grep -q \"focus: QDPopupButton 'S\" \"$L\" && ! grep -q \"focus: QDPopupButton 'NO'\" \"$L\"; then sleep 3; python tools/playtest/keys.py right; sleep 2; grep -q \"focus: QDPopupButton 'NO'\" \"$L\" && python tools/playtest/keys.py enter; fi; sleep 2; done" || { echo "no main menu"; exit 1; }
sleep ${MENUWAIT:-4}  # the main menu ignores keys right after it appears
for i in 1 2 3 4 5 6; do
  sleep 3
  python tools/playtest/keys.py enter:150
  sleep 3
  grep -q "show: GLOBAL_LOADING_BARPMU" "$L" && break
done
timeout 180 sh -c "until grep -q \"GLOBAL_LOADING_BARPMU.QDF_hide\" \"$L\"; do python tools/playtest/keys.py; sleep 2; done" || { echo "level did not load"; exit 1; }
sleep 8
echo "in game"
