"""Discovery: hold the right mouse button, move the mouse by the given offsets and take a screenshot after each
(shots/rmb_<i>.png, 640x360). Usage: python tools/playtest/rmbshots.py dx,dy [dx,dy ...]"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import keys
from PIL import ImageGrab
import ctypes, ctypes.wintypes as W

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
u = ctypes.windll.user32
u.SetProcessDPIAware()


def grab(path):
    h = u.FindWindowW('Renderer', 'Detroit: Become Human')
    r = W.RECT(); u.GetClientRect(h, ctypes.byref(r))
    pt = W.POINT(0, 0); u.ClientToScreen(h, ctypes.byref(pt))
    img = ImageGrab.grab(bbox=(pt.x, pt.y, pt.x + r.right, pt.y + r.bottom), all_screens=True)
    img.thumbnail((640, 360))
    img.save(path)


if not keys.front():
    sys.exit('game not in front')
keys.mouse(0, 0, 0x8)
time.sleep(1.8)
grab(os.path.join(ROOT, 'shots', 'rmb_0.png'))
for i, a in enumerate(sys.argv[1:], 1):
    dx, dy = (int(v) for v in a.split(','))
    keys.mouse_move(dx, dy, 10)
    time.sleep(0.7)
    grab(os.path.join(ROOT, 'shots', f'rmb_{i}.png'))
keys.mouse(0, 0, 0x10)
