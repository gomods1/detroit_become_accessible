"""Scan the running game's memory. Usage: memscan.py <text> [--wide|--ascii|--both] [--max N]
Prints addresses with module+offset when inside a module. Read-only (ReadProcessMemory)."""
import ctypes, ctypes.wintypes as W, sys, re, subprocess
k=ctypes.WinDLL('kernel32',use_last_error=True)
class MBI(ctypes.Structure):
    _fields_=[('BaseAddress',ctypes.c_void_p),('AllocationBase',ctypes.c_void_p),('AllocationProtect',W.DWORD),('pad',W.DWORD),
              ('RegionSize',ctypes.c_size_t),('State',W.DWORD),('Protect',W.DWORD),('Type',W.DWORD),('pad2',W.DWORD)]
def pid_of(name='DetroitBecomeHuman.exe'):
    out=subprocess.run(['tasklist','/FI',f'IMAGENAME eq {name}','/FO','CSV','/NH'],capture_output=True,text=True).stdout
    m=re.search(r'"[^"]+","(\d+)"',out); return int(m.group(1)) if m else None
class Proc:
    def __init__(s,pid=None):
        s.pid=pid or pid_of(); s.h=k.OpenProcess(0x0410,False,s.pid)
        if not s.h: raise SystemExit('cannot open process')
    def regions(s):
        a=0; m=MBI()
        while k.VirtualQueryEx(s.h,ctypes.c_void_p(a),ctypes.byref(m),ctypes.sizeof(m)):
            if m.State==0x1000 and (m.Protect & 0xEE) and not (m.Protect & 0x100): yield m.BaseAddress, m.RegionSize
            a=(m.BaseAddress or 0)+m.RegionSize
            if a>=0x7fffffffffff: break
    def read(s,a,n):
        b=ctypes.create_string_buffer(n); r=ctypes.c_size_t()
        k.ReadProcessMemory(s.h,ctypes.c_void_p(a),b,n,ctypes.byref(r)); return b.raw[:r.value]
    def scan(s,pat,maxhits=50):
        hits=[]
        for base,size in s.regions():
            off=0
            while off<size:
                n=min(size-off,64<<20); d=s.read(base+off,n)
                i=d.find(pat)
                while i>=0:
                    hits.append(base+off+i)
                    if len(hits)>=maxhits: return hits
                    i=d.find(pat,i+1)
                off+=n
        return hits
if __name__=='__main__':
    t=sys.argv[1]; mode='--both'; mx=50
    for a in sys.argv[2:]:
        if a.startswith('--max'): pass
    if '--wide' in sys.argv: mode='--wide'
    if '--ascii' in sys.argv: mode='--ascii'
    p=Proc()
    for enc in (['utf-16le'] if mode=='--wide' else ['ascii'] if mode=='--ascii' else ['ascii','utf-16le']):
        hs=p.scan(t.encode(enc))
        print(enc,len(hs),[hex(h) for h in hs[:30]])
