"""Discovery: hold the right mouse button and sweep the mouse in a grid (05M graffiti symbol search), printing the
mod log lines that appear (HUD, analysis, trace of MP_ANALYZEHUD_2D / reticle state). Dev experiment, not a player
action. Usage: python tools/playtest/rmbsweep.py [step_px=120] [cols=9] [rows=7]"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import keys

LOG = r'S:\steam\steamapps\common\Detroit Become Human\dbh_access\DetroitAccess.log'
step = int(sys.argv[1]) if len(sys.argv) > 1 else 120
cols = int(sys.argv[2]) if len(sys.argv) > 2 else 9
rows = int(sys.argv[3]) if len(sys.argv) > 3 else 7
if not keys.front():
    sys.exit('game not in front')
f = open(LOG, encoding='utf-8', errors='replace')
f.seek(0, 2)
keys.mouse(0, 0, 0x8)  # RMB down
time.sleep(1.5)
# Start at the top-left corner of the grid, then serpentine.
keys.mouse_move(-step * (cols // 2), -step * (rows // 2), 20)
for r in range(rows):
    for c in range(cols):
        time.sleep(float(os.environ.get("DWELL", "0.25")))
        for line in f.readlines():
            if any(k in line for k in ('hud:', 'Spoke', 'iCurrentClue', 'reticleState=1', 'reticleState=2', 'targetCount=1')):
                print(f'r{r} c{c}', line.strip()[:200])
        if c < cols - 1:
            keys.mouse_move(step if r % 2 == 0 else -step, 0, 6)
    keys.mouse_move(0, step, 6)
keys.mouse(0, 0, 0x10)  # RMB up
