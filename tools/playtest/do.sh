#!/bin/sh
# Player keys only: pick a scanner item (pick.sh CATEGORY "name part"), then Enter (walk there, search, perform the
# prompt when drawn), wait ${W:-15} s and print what was said. Usage: do.sh Lugares "Studio Jar Clean"
cd "$(dirname "$0")/../.."
sh tools/playtest/pick.sh "$1" "$2" || exit 1
W=${W:-15} G="${G:-Spoke|sequence|subtitle|perform|search:}" sh tools/playtest/k.sh enter
