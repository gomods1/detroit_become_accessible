#!/bin/sh
# Walk to a scanner item (dev select + B), Enter to search around it; then do what the game asks there, as a player
# would on hearing it: hold Q on a look hint ("mantén Q para mirar"; 05K memories are recovered by looking), or let
# Enter perform its action; afterwards perform a bare exit prompt ("OBSERVAR, flecha arriba") so Kara is free again.
# Usage: look_at.sh "Name part" [wait_s]
cd "$(dirname "$0")/../.."
L="/s/steam/steamapps/common/Detroit Become Human/dbh_access/DetroitAccess.log"
sh tools/playtest/dev.sh select "$1" | grep Spoke | tail -1
n=$(wc -l < "$L")
python tools/playtest/keys.py b
# The walk ends when the player hears it end ("Has llegado", "Detenido a ...") and no door detour or search follows
# within 5 s (a door opened on the way resumes the walk 3 s after it; a path error stop is not the end: the door detour takes over).
k=$n
for i in 1 2 3 4 5 6; do
  timeout 150 sh -c "until tail -n +$k \"$L\" | grep -q 'Has llegado\|Detenido a\|Atascado\|search: gave\|steer ended'; do sleep 0.5; done"
  k=$(wc -l < "$L"); sleep 5
  tail -n +$k "$L" | grep -q 'route: door handled\|search: attempt\|Caminando hacia\|perform: \|search: prompt drawn' || break
done
m=$(wc -l < "$L")
python tools/playtest/keys.py enter   # search around it: its action or look hint shows once it is on screen
timeout 90 sh -c "until tail -n +$m \"$L\" | grep -q 'mantén Q para mirar\|perform: .*kind'; do sleep 0.5; done" || echo "  nothing shown"
if tail -n +$m "$L" | grep -q 'mantén Q para mirar' && ! tail -n +$m "$L" | grep -q 'perform: .*kind'; then
  python tools/playtest/keys.py b
  sleep 0.3
  python tools/playtest/keys.py q:3500
fi
sleep ${2:-12}
# A bare prompt (no target in brackets) after the action is its exit: perform it.
k=$(wc -l < "$L")
if tail -n +$m "$L" | grep "prompt 0" | tail -1 | grep -qv "("; then python tools/playtest/keys.py enter; sleep 4; fi
tail -n +$n "$L" | grep -E "Spoke|flowchart|hud:|scenes: seq|route:|perform:" | cut -c1-170 | tail -14
