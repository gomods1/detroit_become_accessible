"""Capture the game's client area to shots/<name>.png. Usage: python tools/playtest/shot.py name [--nofront]
Brings the window to the front (Vulkan windowed output is not captured by PrintWindow) and grabs the screen area."""
import ctypes, ctypes.wintypes as W, sys, os, time
from PIL import ImageGrab
u = ctypes.windll.user32
u.SetProcessDPIAware()
h = u.FindWindowW('Renderer', 'Detroit: Become Human')
if not h: sys.exit('no window')
if '--nofront' not in sys.argv and u.GetForegroundWindow() != h:
    u.keybd_event(0x12, 0, 0, 0); u.keybd_event(0x12, 0, 2, 0)
    u.ShowWindow(h, 9); u.SetForegroundWindow(h); time.sleep(0.6)
r = W.RECT(); u.GetClientRect(h, ctypes.byref(r))
pt = W.POINT(0, 0); u.ClientToScreen(h, ctypes.byref(pt))
img = ImageGrab.grab(bbox=(pt.x, pt.y, pt.x + r.right, pt.y + r.bottom), all_screens=True)
os.makedirs('shots', exist_ok=True)
name = next((a for a in sys.argv[1:] if not a.startswith('--')), 'shot')
p = f'shots/{name}.png'
img.save(p)
print(p, img.size)
