#!/bin/sh
# Player keys only: pick a Places item by name, Enter (walk there and examine), then act on each sub-prompt the mod
# speaks within the next seconds (follow.py: Enter for holds, arrows for directions). Usage: clue2.sh "Living Body"
cd "$(dirname "$0")/../.."
sh tools/playtest/pick.sh Lugares "$1" || exit 1
python tools/playtest/keys.py enter
python tools/playtest/follow.py ${S:-25} | grep -E "Spoke \(event\)|>>>" | cut -c1-170
