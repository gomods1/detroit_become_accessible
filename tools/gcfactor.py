"""Read / write GS_GAME_CONFIG difficulty timer factors (+0x7a8/+0x7ac/+0x7b0, written by
SetDifficultyScriptTimerFactor_0..2) in the running game. Experiment tool. Run without -I.
  python tools/gcfactor.py            print
  python tools/gcfactor.py 3.0        set all three"""
import sys, os, struct, ctypes
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import entprobe as e
gc = e.sq(e.g(0x142a177b0)); inst = e.sq(gc + 0x160)
offs = list(range(0x768, 0x7b4, 4))
if len(sys.argv) > 1:
    v = struct.pack('<f', float(sys.argv[1]))
    k = ctypes.windll.kernel32
    h = k.OpenProcess(0x0038, 0, e.p.pid)
    for o in (0x7a8, 0x7ac, 0x7b0):
        n = ctypes.c_size_t()
        k.WriteProcessMemory(h, ctypes.c_void_p(inst + o), v, 4, ctypes.byref(n))
for o in offs:
    print(hex(o), round(struct.unpack('<f', e.p.read(inst + o, 4))[0], 3))
