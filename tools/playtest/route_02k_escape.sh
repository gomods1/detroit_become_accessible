#!/bin/sh
# 02K after the fight with Todd ("HUIR"): B to the front door (the walk retraces Kara's trail down the stairs while
# she leads Alice), then, once the objective "take the bus" names the bus nearby, B straight away (as a player
# would after hearing "For the objective: Bus ... B: go there"). Run qte.py --keys alongside for the door fight.
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
waitfor() { n=$(wc -l < "$L"); timeout ${2:-60} sh -c "until tail -n +$n \"$L\" | grep -aq \"$1\"; do sleep 0.3; done"; }
waitfor "hud: 'HUIR'" 400 || { echo "no HUIR"; exit 1; }
sleep 1.5
sh tools/playtest/select_item.sh "Main Door" >/dev/null && python tools/playtest/keys.py b
waitfor "objective THOUGHTS_0201K_TAKEBUS\|MENU_FLOWCHART" 150 || { echo "no bus objective"; exit 1; }
sleep 0.5
python tools/playtest/keys.py b
waitfor "MENU_FLOWCHART" 200
grep -a "MENU_FLOWCHART" "$L" | tail -1 | cut -c1-150
