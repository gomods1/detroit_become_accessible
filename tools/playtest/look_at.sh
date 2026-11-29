#!/bin/sh
# Walk to a scanner item (dev select + B), then hold Q (the game's look key) as soon as the game shows its look
# hint ("mantén Q para mirar"); 05K memories are recovered by looking. Prints what followed.
# Usage: look_at.sh "Name part" [wait_s]
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
sh tools/playtest/dev.sh select "$1" | grep Spoke | tail -1
n=$(wc -l < "$L")
python tools/playtest/keys.py b
timeout 60 sh -c "until tail -n +$n \"$L\" | grep -q 'autowalk: stop\|steer ended'; do sleep 0.5; done"
m=$(wc -l < "$L")
python tools/playtest/keys.py enter   # search around it: the look hint shows once it is on screen
timeout 40 sh -c "until tail -n +$m \"$L\" | grep -q 'mantén Q para mirar'; do sleep 0.5; done" || echo "  no look hint"
python tools/playtest/keys.py b
sleep 0.3
python tools/playtest/keys.py q:3500
sleep ${2:-12}
tail -n +$n "$L" | grep -E "Spoke|flowchart|hud:|scenes: seq|route:" | cut -c1-170 | tail -12
