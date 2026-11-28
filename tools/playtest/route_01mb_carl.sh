#!/bin/sh
# 01MB "The Painter" from the "wake Carl" checkpoint: walk to Carl, open the curtains, injection, carry him.
cd "$(dirname "$0")/../.."
D=tools/playtest
sh $D/select_item.sh Carl && python $D/keys.py b
T=60 P="CORRE LAS CORTINAS" sh $D/wait.sh >/dev/null
sleep 2
sh $D/go.sh "Bedroom Curtains" 3
T=60 P="ADMIN" sh $D/wait.sh >/dev/null
T=20 P="zzzz" sh $D/wait.sh >/dev/null   # Carl's lines: the injection is offered after them
sh $D/go.sh Syringe 3
T=30 P="sentido antihorario" sh $D/wait.sh >/dev/null; sleep 1; python $D/keys.py enter
T=60 P="mantén E" sh $D/wait.sh >/dev/null; sleep 1; python $D/keys.py enter
T=90 P="Spoke (event): mantén Q" sh $D/wait.sh >/dev/null; sleep 2; python $D/keys.py enter
T=60 P="Spoke (event): mantén Q" sh $D/wait.sh >/dev/null; sleep 2; python $D/keys.py enter
