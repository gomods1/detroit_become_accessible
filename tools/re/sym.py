"""Resolve module offsets of the mod dll to function+offset with dbghelp and the build's pdb.
Usage: python tools/re/sym.py <dinput8.dll of that build> 0x113d0c [0x...]"""
import ctypes as C
import ctypes.wintypes as W
import os
import sys

dbg = C.WinDLL("dbghelp.dll")
proc = W.HANDLE(0x1234)  # any unique value works when no real process is attached


class SYMBOL_INFO(C.Structure):
    _fields_ = [("SizeOfStruct", W.ULONG), ("TypeIndex", W.ULONG), ("Reserved", C.c_ulonglong * 2),
                ("Index", W.ULONG), ("Size", W.ULONG), ("ModBase", C.c_ulonglong), ("Flags", W.ULONG),
                ("Value", C.c_ulonglong), ("Address", C.c_ulonglong), ("Register", W.ULONG),
                ("Scope", W.ULONG), ("Tag", W.ULONG), ("NameLen", W.ULONG), ("MaxNameLen", W.ULONG),
                ("Name", C.c_char * 512)]


class LINE64(C.Structure):
    _fields_ = [("SizeOfStruct", W.DWORD), ("Key", C.c_void_p), ("LineNumber", W.DWORD),
                ("FileName", C.c_char_p), ("Address", C.c_ulonglong)]


dll = os.path.abspath(sys.argv[1])
dbg.SymSetOptions(0x2 | 0x10)  # UNDNAME | LOAD_LINES
dbg.SymInitialize(proc, os.path.dirname(dll).encode(), False)
dbg.SymLoadModuleEx.restype = C.c_ulonglong
base = 0x180000000
got = dbg.SymLoadModuleEx(proc, None, dll.encode(), None, C.c_ulonglong(base), 0, None, 0)
if not got:
    sys.exit("SymLoadModuleEx failed")
for a in sys.argv[2:]:
    addr = base + int(a, 16)
    si = SYMBOL_INFO(); si.SizeOfStruct = C.sizeof(SYMBOL_INFO) - 512 + 1; si.MaxNameLen = 511
    disp = C.c_ulonglong(0)
    name = "?"
    if dbg.SymFromAddr(proc, C.c_ulonglong(addr), C.byref(disp), C.byref(si)):
        name = f"{si.Name.decode()}+0x{disp.value:x}"
    ln = LINE64(); ln.SizeOfStruct = C.sizeof(LINE64); d2 = W.DWORD(0)
    where = ""
    if dbg.SymGetLineFromAddr64(proc, C.c_ulonglong(addr), C.byref(d2), C.byref(ln)):
        where = f"  {os.path.basename(ln.FileName.decode())}:{ln.LineNumber}"
    print(f"{a}: {name}{where}")
