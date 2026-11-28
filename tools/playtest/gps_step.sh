#!/bin/sh
# One blind "follow the objective" step: select the GPS destination if any, walk there (B) with autoplay running.
# Usage: gps_step.sh [autoplaySeconds]
cd "$(dirname "$0")/../.."
sh tools/playtest/select_item.sh "Destino GPS" || { echo "no GPS"; sh tools/playtest/autoplay.sh ${1:-60} 1; exit 0; }
(sh tools/playtest/autoplay.sh ${1:-90} 1 &)
python tools/playtest/keys.py b:100
sleep ${1:-90}
