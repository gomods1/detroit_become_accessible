"""Send keys to the game window with SendInput scancodes. Usage: keys.py KEY[:holdms] | mouse:dx,dy[,steps] | lmb | rmb | lmb:ms ... (names: up down left right enter esc space tab bksp f1..f12, letters)
Brings the game window to the front first."""
import ctypes, ctypes.wintypes as W, sys, time
u=ctypes.windll.user32
SC={'esc':1,'enter':0x1c,'space':0x39,'tab':0x0f,'bksp':0x0e,'up':0x48,'down':0x50,'left':0x4b,'right':0x4d,'lshift':0x2a,'lctrl':0x1d,'lalt':0x38,
    'home':0x47,'end':0x4f,'pgup':0x49,'pgdn':0x51,'del':0x53,'ins':0x52}
for i,c in enumerate('1234567890'): SC[c]=2+i
for c,v in zip('qwertyuiop',range(0x10,0x1a)): SC[c]=v
for c,v in zip('asdfghjkl',range(0x1e,0x27)): SC[c]=v
for c,v in zip('zxcvbnm',range(0x2c,0x33)): SC[c]=v
for i in range(1,11): SC[f'f{i}']=0x3a+i
SC['f11']=0x57; SC['f12']=0x58
EXT={'up','down','left','right','home','end','pgup','pgdn','del','ins'}
class MI(ctypes.Structure): _fields_=[('dx',W.LONG),('dy',W.LONG),('data',W.DWORD),('fl',W.DWORD),('t',W.DWORD),('x',ctypes.c_size_t)]
class INM(ctypes.Structure): _fields_=[('type',W.DWORD),('mi',MI)]
def mouse(dx,dy,flags=0x1):
    i=INM(0,MI(dx,dy,0,flags,0,0)); u.SendInput(1,ctypes.byref(i),ctypes.sizeof(i))
def mouse_move(dx,dy,steps=20,delay=0.01):
    for k in range(steps): mouse(int(dx/steps),int(dy/steps)); time.sleep(delay)
class KI(ctypes.Structure): _fields_=[('vk',W.WORD),('sc',W.WORD),('fl',W.DWORD),('t',W.DWORD),('x',ctypes.c_size_t)]
class IN(ctypes.Structure): _fields_=[('type',W.DWORD),('ki',KI),('pad',ctypes.c_byte*8)]
def send(name,up):
    if not up and not is_front(): guard()
    fl=0x8|(0x2 if up else 0)|(0x1 if name in EXT else 0)
    i=IN(1,KI(0,SC[name],fl,0,0)); u.SendInput(1,ctypes.byref(i),ctypes.sizeof(i))
def game_window():
    return u.FindWindowW('Renderer','Detroit: Become Human')
def is_front():
    h=game_window(); return bool(h) and u.GetForegroundWindow()==h
def front(tries=8):
    """Bring the game window to the foreground and verify it (never send keys to another window)."""
    k32=ctypes.windll.kernel32
    for _ in range(tries):
        h=game_window()
        if not h: time.sleep(1); continue
        if u.GetForegroundWindow()==h: return True
        if u.IsIconic(h): u.ShowWindow(h,9)
        fg=u.GetForegroundWindow(); me=k32.GetCurrentThreadId()
        ft=u.GetWindowThreadProcessId(fg,None) if fg else 0
        gt=u.GetWindowThreadProcessId(h,None)
        # Alt tap releases the foreground lock; AttachThreadInput lets SetForegroundWindow succeed.
        u.keybd_event(0x12,0,0,0); u.keybd_event(0x12,0,2,0)
        if ft: u.AttachThreadInput(me,ft,True)
        u.AttachThreadInput(me,gt,True)
        u.BringWindowToTop(h); u.SetForegroundWindow(h); u.SetFocus(h)
        if ft: u.AttachThreadInput(me,ft,False)
        u.AttachThreadInput(me,gt,False)
        time.sleep(0.6)
        if u.GetForegroundWindow()==h: return True
    return False
def away():
    """Put another window in front (injected Alt+Tab): the game only runs while its own window is in front, so this
    pauses its clock between commands (timed investigations: 02C's Hank leaves after some minutes of game time).
    SetForegroundWindow with thread attach was refused or hung (2026-12-02)."""
    if not is_front(): return True
    for name,up in (('lalt',False),('tab',False),('tab',True),('lalt',True)):
        fl=0x8|(0x2 if up else 0); i=IN(1,KI(0,SC[name],fl,0,0)); u.SendInput(1,ctypes.byref(i),ctypes.sizeof(i)); time.sleep(0.05)
    time.sleep(0.4)
    return not is_front()
def guard():
    if not is_front() and not front(): sys.exit('game not in front: refusing to send keys')
if __name__=='__main__':
    if sys.argv[1:]==['away']: sys.exit(0 if away() else 'game still in front')
    if not front(): sys.exit('game not in front')
    for a in sys.argv[1:]:
        guard()
        if a.startswith('wait'): time.sleep(int(a[4:])/1000); continue
        if a.startswith('mouse:'):  # mouse:dx,dy[,steps]  relative move
            v=[int(x) for x in a[6:].split(',')]; mouse_move(v[0],v[1],v[2] if len(v)>2 else 20); continue
        if a=='focusclick':  # a real click near the top-right corner: SetForegroundWindow alone leaves the game
            # without keyboard input (injected arrows / Enter / Home vanished, letters passed; 2026-12-02). Only
            # while no menu button is focused (at launch, before the main menu): a click presses the focused one.
            class R(ctypes.Structure): _fields_=[('l',W.LONG),('t',W.LONG),('r',W.LONG),('b',W.LONG)]
            r=R(); u.GetWindowRect(game_window(),ctypes.byref(r))
            u.SetCursorPos(r.r-40,r.t+40); time.sleep(0.15); mouse(0,0,0x2); time.sleep(0.08); mouse(0,0,0x4); time.sleep(0.3); continue
        if a in ('lmb','rmb'):  # click
            d,up=(0x2,0x4) if a=='lmb' else (0x8,0x10); mouse(0,0,d); time.sleep(0.08); mouse(0,0,up); time.sleep(0.2); continue
        if a.startswith('lmb:') or a.startswith('rmb:'):  # hold ms
            d,up=(0x2,0x4) if a[0]=='l' else (0x8,0x10); mouse(0,0,d); time.sleep(int(a[4:])/1000); mouse(0,0,up); time.sleep(0.2); continue
        combo,_,hold=a.partition(':'); hold=int(hold or 60); parts=combo.split('+')
        for p in parts: send(p,False); time.sleep(0.02)
        time.sleep(hold/1000)
        for p in reversed(parts): send(p,True); time.sleep(0.02)
        time.sleep(0.25)
