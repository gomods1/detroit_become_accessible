#!/bin/sh
# Screenshot of the game at 1280x800 into shots/$1s.png
cd "$(dirname "$0")/../.."
python tools/playtest/shot.py "$1" --nofront > /dev/null && python -c "from PIL import Image; Image.open('shots/$1.png').resize((1280,800)).save('shots/$1s.png')"
