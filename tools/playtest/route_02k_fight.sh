#!/bin/sh
# 02K from the "TODD SE ENFADA" checkpoint (already loaded) to the fight with Todd, without pauses (the scene is
# timed): wall -> upstairs corridor -> when Todd starts on Alice, B to Alice (door detour opens her door) -> Enter. Run qte.py separately if prompts should be answered.
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
waitfor() { n=$(wc -l < "$L"); timeout ${2:-60} sh -c "until tail -n +$n \"$L\" | grep -q \"$1\"; do sleep 0.3; done"; }
waitfor "hud: 'NO TE MUEVAS'" 90
sh tools/playtest/select_item.sh "MPWall Stair" >/dev/null && python tools/playtest/keys.py m && sleep 3 && python tools/playtest/keys.py w:3000
waitfor "prompt .*mantén Q" 30; python tools/playtest/keys.py enter
waitfor "PROTEGE A ALICE" 40; sleep 1
sh tools/playtest/select_item.sh "Todd In Corridor" >/dev/null && python tools/playtest/keys.py b
waitfor "autowalk: stop" 40
waitfor "subtitle: Vamos" 150
sh tools/playtest/select_item.sh "Alice" >/dev/null && python tools/playtest/keys.py b
# the door detour opens her door itself; Enter is left to qte.py / the player
waitfor "autowalk: stop\|prompt .*ABRIR\|prompt .*ENTRAR" 60
echo "at Alice's door"
