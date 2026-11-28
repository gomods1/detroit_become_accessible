#!/bin/sh
# Blind step: select the scanner item starting with $1 (any category), walk there with autoplay running $2 seconds.
cd "$(dirname "$0")/../.."
sh tools/playtest/select_item.sh "$1" || exit 1
(sh tools/playtest/autoplay.sh ${2:-40} 1 &)
python tools/playtest/keys.py b:100
sleep ${2:-40}
